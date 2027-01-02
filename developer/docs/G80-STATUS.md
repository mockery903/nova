# G80 port: feature status

Last updated: 2027-01-01 (Full Sensor at the sensor's own size 2296x1722 with in-camera playback in the default build; 16:9 Full Sensor built; see "Release form"). Latest release: `v1.0.12-g80-beta`; user-facing per-model list: [docs/cameras.md](../../docs/cameras.md). Earlier: 1.0.9 (Smooth ISO stutter with a frame guide fixed; 1.0.8: open gate 4:3 menu, in-camera playback, EVF scaling, EC wheel, clean-view readout, verified frame guide / safe area). Branch `port/signature-resolver`. Published at `github.com/mockery903/nova-compat`. Open gate guide: https://mockery903.github.io/nova/g80-open-gate.html

## Summary

| Status | Rows |
|---|---|
| Done | 31 features |
| Untested | Screenshot (test builds only) |
| Soon | 8 menu rows |
| Not possible | 1 row, plus 2 behaviours (see below) |

Firmware addresses in the compiled sources: 580 resolved, 131 still unresolved (`developer/tools/port13/g80_gap.tsv`). Most of the unresolved ones belong to the Soon features.

The one-app installer now installs, boots and removes NOVA end to end on a real G80 (verified 15 Dec): the card-boot
layout fix (stage-1 `GX80LDR.BIN` + `NOVAG80.BIN`), the layout-aware RAM-key apply, and per-model auto-copy of the
NOVA card files. 15 Dec: USB webcam works on a G80 (1920x1080, 30 fps).

17 Dec: **first G85 confirmed.** A tester's DMC-G85 (region PP, 0x122) installed with the installer and runs NOVA 1.0.4
("NOVA ready", menu on held MENU). Panasonic's G80/G81/G85 1.6 files are one file (same SHA-256); the camera only
takes it under its own model's name, which the installer now writes.

**Card mounted again while NOVA runs (G85 tester, 17 Dec; FIXED in 1.0.5-g80, verified on the owner's G80 17 Dec):** after a card swap,
NOVA did not start (no chip, MENU opens Panasonic's menu) until a battery pull or one start with DISP held. Most likely cause, in
the stage 1 (`src/g80_stage1.S`): on every card mount it undid the running NOVA's hooks and copied `NOVAG80.BIN` over
it *before* NOVA's entry could see its own task alive, so NOVA kept running without hooks. The stage 1 now checks the
journal's task first (`s1_alive`, same test as `unhook.h`) and, when NOVA runs, skips the unhook and the load and only
calls NOVA's entry (which puts back the bytes at 0x800000 and returns). Stage 1 grew to 484 bytes (limit 0x200, also
in `mkg80.py`'s `g80_s1orig.c`). The GX80 card dispatcher already had this check (`fwdisp.c`, "load NOTHING").
Verified on the G80 with 1.0.5-g80: normal start, card out and in with the camera on (NOVA keeps running), and card out
and in with the camera off (NOVA starts). In the last case the camera restarts once by itself before NOVA appears; not
yet checked whether stock firmware does the same after a card swap.

**G80 service mode (18 Dec):** mode dial on **P**, hold **DISPLAY + AF/AE LOCK + RIGHT** while switching on (the GX80's
PLAYBACK + AF/AE LOCK + RIGHT does not work on the G80, and on another dial position the combo gives normal USB). The USB
service interface `04da:2370` then appears. Holding DISPLAY also starts the camera without NOVA. On a normal start
`2370` appears only with init_state 0x40426 = 0 (region unlocked); with 25p / 50p on (state 1) it is `2372`, so the NOVA
Installer needs the DISPLAY start and NOVA Webcam needs 30p / 60p. A DISPLAY start with state 1 turns it into 2 (0x178dc0);
the unlock save (PLAYBACK, hold AF/AE LOCK + UP, switch off) then sets 0 (0x314e52).

**G81 tester (19 Dec):** a DMC-G81 (region EG, 0x102) passed the installer's read-only check (SUPPORTED, stock). The
tester confirmed `DISPLAY + AF/AE LOCK + RIGHT` opens `04da:2370` directly, while `DISPLAY + AF/AE LOCK` without RIGHT
shows ROM BACKUP but does not open the service interface. They also found the camera's power saving stays active in
service mode and switched it off after about five minutes mid-read; `Setup > Economy > Sleep Mode` OFF fixed it. Both
are now in the installer prompts and the install / beta guides (all models). Install and removal on the G81 not yet
reported.

**Settings block (G80):** 0x40000 (0x4800 bytes) plus a slot image at 0x44800, from two flash slots (0x40c20000 /
0x40c40000, writer 0x32591a). Start-up (0x2daa40) keeps 0x40000 when its generation token 0x40416 matches the slot's,
otherwise copies the slot over it. 0x40416 is that token, not a USB flag: an earlier note here (and builds 8cc2887 /
fr3-fr5) wrote it and made the camera load the other copy. Do not write it.

**NOVA journal gotcha:** `p_poke16` / `p_poke8` note the old value in the warm-restart journal, and the next NOVA start
writes it back. For a camera setting that has to survive power-off (like init_state), use a plain store. That cost a
day of Frame rates tests on 18 Dec. Other U-area writes through `p_poke*` need the same check.

Status words:

- **Done**: works on a real G80.
- **Untested**: ported and builds, but not yet tried on a G80. The menu row shows an UNTESTED tag.
- **Soon**: can be ported, but has not been yet. The menu row is greyed out and shows SOON.
- **In progress**: someone is working on it now.
- **Not possible**: does not work on the G80, or is not needed there. The menu row is hidden.

The menu tags come from `developer/src/model_ui.c`. When a feature's status changes, update that table, this file and
the user-facing per-model list [docs/cameras.md](../../docs/cameras.md) together. A new feature, a model-only feature or
a new release also goes into docs/cameras.md.

## Done (verified on a G80)

| Feature | Notes |
|---|---|
| Install (key flash, then loader flash) and SD loader | Two-stage flash. NOVA loads from the card at every boot. |
| Films, looks and Live LUT | Films are also in recorded video (verified 14 Dec). The live view during recording may look like the film is off; the file has it. |
| 29:59 recording limit removed | |
| Auto ISO limits (`g9_ae`) | ISO caps at the limit you set (tested at 800). |
| Folder and file name info (`g9_folder`) | |
| Hidden quality (extra Rec Quality modes) | G80 quality ids are the GX80 ids + 5. The names show the measured bitrates. |
| Hidden quality audio repair | Runs in the camera after a recording, or at boot for the last clip. |
| Rough grain | Colour is kept. JPEG only. |
| NOVA status chip | Uses the free-spot search on the G80. |
| Native WB / ISO / aperture / focus overlays | Work alongside NOVA. |
| Synchro Scan | Verified 17 Dec (Creative Video M, 1080 30p, 100 Hz against 50 Hz mains): no banding from 1/30 to 1/800. Two fixes: menu 1/125 reaches the camera as 1/120 (now matched within half a 1/3 step), and a frequency longer than one frame (1080 30p reads the sensor at 60 fps, so below about 60 Hz) now shows "too low for this mode, use … Hz or more" instead of being cut silently. Still off from 1/1000 up: the camera recomputes the line count there (G80 0x29b632). |
| Smooth ISO (Creative Video M) | Verified 18 Dec. Auto (NOVA meters, ISO 200 up to ISO Auto max.) and Manual (your ISO + EC, every click a smooth S-curve). With Synchro Scan the rear wheel is EC (1/3 EV a click, range set in the menu) and the shutter display holds 1/hz. EV and real ISO readout above the meter; the camera's own ISO is your setting, shown dimmed with a hollow SET tag. Recording: the camera's gain is 1 EV lower in record mode at the same ISO; NOVA passes that through in the same frame, so starting and stopping a recording changes nothing (siso28/29). 19 Dec (isod2): in record mode the camera computes Bv differently, by an amount that depends on the ISO set (open gate 4K 24p, same scene: ISO 6400 read 1.1 EV brighter, ISO 800 0.1 EV darker), so AUTO ISO walked at every record start (6400: 2200 -> 1000). Now the total is held 48 frames at each record start/stop and the leftover error becomes the meter zero (sg_moff); user-verified at ISO 800 and 6400. Fast first approach after boot (sg_acq) added, boot speed not yet confirmed. Diagnostic tag line: SG_DIAG in expo.c. |
| Tone tuner, Colour mixer, WB warmth, WB tint | Verified 14 Dec. |
| Red frame while recording | Verified 14 Dec. |
| Film WB, Apply instantly | Verified 14 Dec. |
| Exposure comp. in M | Verified 14 Dec. |
| WB / style while recording | Verified 14 Dec (NOVA Fn page, last row). Needed the Fn-slot re-apply after recording. |
| L.Monochrome D in Photo Style | Verified 14 Dec. Works only with no film and no V-Log LUT loaded: a loaded film replaces the Photo Style curves (same as on the GX80). |
| Night mode | Verified 14 Dec, after fixing three firmware checks that read the wrong G80 addresses. |
| AF point scope | Verified 14 Dec, after fixing the magnification / position fields (+0x9c). The magnified view looks brighter than live view: probably the camera's own MF-assist behaviour (it does not simulate exposure); to confirm. |
| Operation lock (Lock DISP. / cursor keys / dials) | Verified 14 Dec. There is no on-screen sign that the lock is on; a toast or icon would help. |
| NOVA Fn (Fn1, WB: Daylight, Style: Vivid, Open NOVA) | Verified 14 Dec after two fixes: Fn table address and the G80's moved mode / WB / style fields. Correction 30 Dec: the Style functions never set the style (the ported style check pointed into another function); fixed 30 Dec with the G80's own style routine 0x3d6d96, camera-verified (P / A / S / M and Creative Video only). |
| USB webcam | Verified 15 Dec: 1920x1080 at 30 fps in the NOVA Webcam app (recording mode, live view, no HDMI cable). E2 USB reads reach 30 MB/s at 256 KiB chunks. Camera microphone (15 Dec): with the virtual HDMI attach the firmware's audio monitor (0xa0678 -> mon_out_rec_start) DMAs 48 kHz s16 stereo into ring 0x150f4500 (0x18000 B, write pointer 0x01d96da0); the PC follows it and serves http://127.0.0.1:8080/audio.wav, and picture + sound together at http://127.0.0.1:8080/obs for an OBS Browser source ("Control audio via OBS", ~0.1 s sound buffer). Verified in OBS 15 Dec. No camera code; no sound while recording. Notes below. |
| Frame rates: 30p/60p or + 25p/50p (Video page) | Verified 18 Dec on an EG body (area 0x109). The camera picks its system frequency once at boot (0x178b98 -> word0 of 0x1d9c51c, read by the quality check 0x2e410c: 0 = list 0x662248, 1 = 0x66226a with 4K 25p, FHD 50p/25p, HD 25p). Word0 = 1 when the saved initial-settings state 0x40426 is not 0 and the area is one of the 24 PAL areas of 0xbf3f6. The row writes that state (0 or 1) and asks for a restart. Files checked: FHD 25.00 / 50.00 / 29.97 fps and 4K 25.00 fps, full length. With + 25p/50p AVCHD offers the PAL set only, the USB service interface needs the DISPLAY + AF/AE LOCK + RIGHT start (dial on P), and NOVA Webcam needs 30p / 60p. The row writes the state with a plain store (not `p_poke16`, whose journal undid it at the next start); round trip both ways verified 18 Dec. Changing word0 at run time is not enough: the sensor timing is set at boot (a Hidden-quality 25p id recorded 59.94 fps and stopped after 270 frames). |
| Webcam: camera HUD (experimental) | Verified 15 Dec on NOVA 1.0.3: the rear-screen info (mode, settings row, exposure row, Fn tabs, NOVA menu) over the webcam picture in true colours. The G80 draws no HDMI OSD in webcam mode, so the rear-screen OSD is used: 1024x768 surface, stride 4096 (hdr 0x164, UCAM_CAP_OSDSTR), pixels 0xRRGGBBAA (osd_flags bit 3), picture rectangle at LCD object +0x44/+0x4c. The PC overlays the whole 720x480 OSD when the picture is letterboxed (info rows sit in the bars), so the HUD is ~16 % flatter. Nothing is cropped: the camera draws its bottom bar to the LCD edge (OSD rows 424..474). The 1024x768 surface is the EVF size; rows/columns outside 720x480 hold stale EVF screens. With the eye at the EVF the layout is 1024x768 and the PC still shows only 720x480 (not handled). With the NOVA menu open the stream drops to ~11 fps |
| Open gate 4:3 menu | Verified 19 Dec. Rows Open Gate (Off / 4:3 / 3:2) and Image Area (Auto / Crop / Full Sensor 2.3K); live tag + toast + help panel show the sensor area, readout and file size. Full Sensor 4:3 at 25p/30p (2296x1722 read, upscaled 3328x2496); 4:3 Crop 24p (4K detail); 3:2 Crop 30p. Pauses on unsupported Rec Quality (tag turns amber, says which to set). See "Open gate limits". |
| Open gate and E-Stabilization (78eead0) | 23 Dec (issue #63): E-Stabilization (Video) ON froze live view in every open gate set (4:3 Crop 24p, Full Sensor 24/25/30p, 3:2 Crop 30p; NOVA menu alive, power switch dead, battery pull). Open gate now pauses while it is on (GATE hollow, "Open gate: set E-Stab. off"). Setting = settings working copy 0x40098 bit 0x08 CLEAR when on (service-USB diff off/on/off, follows the menu live; 0x400f7 1c/0f moves with it, unused). Camera-tested (es1, 1a0522e2): pause works. In-body stabilizer (Operation Mode) with open gate: not tested separately |
| Open gate tag modes | Verified 19 Dec. Full / Compact / Auto / Off (default Auto): Auto shows the full tag 3 s after a change, then compact; a paused (amber) open gate always shows full. |
| In-camera playback of open gate clips | Verified 19 Dec. NOVA marks each new open gate clip so the camera's own playback accepts it (a couple of seconds after recording on the shooting screen; if the camera was switched off first, at the next start). 1.0.7-and-earlier clips play only on a computer. |
| EVF scaling | Verified 19 Dec. The NOVA menu and live-view elements (tag, frame, readouts, guides) fill the 1024x768 EVF surface like the monitor. A few labels still sit slightly off the camera's icons. |
| EC wheel (Off / Rear / Front) | Verified 19 Dec. Default Off. With Smooth ISO the chosen wheel is exposure comp (1/3 EV a click); shutter (rear) or aperture (front) holds. Also used by Synchro Scan. Menu rows renamed EC wheel direction / range. |
| Clean view readout | Verified 19 Dec. In DISP info-off, NOVA's EV / ISO and Hz tag show while you change a value and until the ISO glide settles; at the Auto ISO limit the ISO alone blinks at the bottom. |
| Look colour, Texture (video / live), Hue per colour, ISO Auto max. (video), Exposure offset adjust | Verified 22 Dec (removed from `UNTESTED[]` in `model_ui.c`). |
| Frame guide, Safe area (native pass) | Verified 19 Dec. Drawn by the camera's GUI pass under its own icons, no gaps. Safe area sits inside the frame guide when one is on (16:9 + 9:16: inside the 16:9). Replaces the 14 Dec "gaps" result below. |

## Untested (ported, needs a camera test)

Test each row on the G80. When it works, move it from `UNTESTED[]` in `model_ui.c` to this file's Done table.

| Row | How to test | Result (14 Dec) |
|---|---|---|
| Screenshot | Test builds only; not in the normal build | — |

### USB webcam port notes (15 Dec, now Done)

Every address the 1080p path calls, patches or reads was checked against the G80 disassembly (`fwdis.py` / `fwtwin.py`
/ `litvote.py` in `developer/tools/port13`), not taken from the resolver alone. Three resolver results were wrong and
are fixed in `g80_override.tsv`: the WLV start/stop callbacks (0x1e7281 / 0x1e7283), the condition flags
(0x1d9d03c = base + 0x38) and two bitmasks that were rewritten as addresses. Found by hand: memory-block list
0x3e01ea0, allocator vtable 0x6f9f08, HPD site 0x22ee04 (+ byte 0x1f8113d), output-format selector 0x2a1dfa,
mode-switch follow-up 0x26ffbe. G80 layout differences handled in `usbcam.h` (`UCAM_DSH` etc.): display-object fields
from 0xa0 sit 8 bytes later, the layer record is one word longer (9-word encoder descriptor, buffer object at +0x30),
and the patch sites have G80 original bytes. The PC app needs no change (no model check; the header scan covers
0x822000..).

Checked on top of the addresses: the encoder job callee (0x2e92ea: job 0x30 bytes, 0x24-byte descriptor copy, buffer
object at +0x28), condition 2 (raised and cleared by the same TV-attach code, 0x14f23a = v12 0x12e8c2), and the
second HDMI predicate the state machine uses (0x2a0414 -> 0x233338). That one is NOT G80-only: it is the twin of
v1.2 0x2895d0 -> 0x21de1a, which the GX80 port never forced either (the G80 version adds one tail check).

Camera test 15 Dec: all risks below cleared (stream ran at 1080p30, no freeze).

Risks before the camera test:

- **R1 work area and its uncached alias.** The ring and the 4 MiB output buffer use 0x0c000000.. (written through
  0x1c000000..) as on the GX80. Offline evidence only: the postboot1 memory tables hold the same R1 constants in the
  same order, and both firmwares load the same spread of 0x1c... literals. The block-list guard (now at the G80
  address) stops the stream if the camera claims that memory. If the camera freezes at the first frame, suspect this.
- **Transport.** The PC reads frames with the firmware's CBW E2 command (G80 handler 0x13b42ae, exact twin) and writes
  commands with op 0x9c. 0x9c is proven in normal mode on the G80 (installer RAM-key step); E2 has not been run on a
  G80 yet. Read-only check first: `python webcam/engine/e2bench.py` (camera on, NOVA loaded). Ran 15 Dec: 6.3 MB/s at
  16 KiB chunks, 30.4 MB/s at 256 KiB.
- **Recovery.** A freeze is RAM-only: battery pull. Pull the SD card to boot stock.

## Roadmap after 1.0.12-g80-beta (agreed with the owner, 23 Dec 2026)

| # | Item | What | Estimate |
|---|---|---|---|
| 1 | S9 menu in the camera font | DONE 23 Dec, camera-tested by the owner (payload 0781ed7e, "works perfectly"): F_S9L pixels gone (asset_blob_s9 73029 -> 39915 B, payload _end 0x90e3b4 -> 0x9063b4); S9 text through natfont.c at 100 / 87 / 80 / 65 % (s9menu.c s9_pct); the condensed width (SX_COND) has no camera equivalent: long labels / values get "..." sooner; prewarm waits while S9 draws (emulator: S9 + HUD set overfilled the 96 KB cache; S9 alone settles at 388 letters, 36 KB); My Menu check mark drawn as two strokes (no U+2713 in the camera font); S9 under ja / zh / ko / vi again (s9_on guard gone). GX80 53b9fd06 | camera test |
| 2 | AF tuning | Capture DONE 23 Dec (USB, 0x1f80000..0x1fa0000): focus mode 0x1f8b69d (AFS 4 / AFC 5); Continuous AF (video) 0x1f8b6dc (copies 0x1f821b0, 0x1f886b8), toggled off/on; AFC also 0x1f81e4c.. / 0x1f88354.. 7 -> 245; with CAF on a callback list at 0x1f96f90 holds code 0x2d7062 / 0x2d7080. Static check 23 Dec: 0x2d7062 / 0x2d7080 are the 60 s screen-slim timers (ids 8/9, clean view), not AF; the changed bytes sit in settings / UI structs 0x1f882e8 and 0x1f8af28, not the AF engine. Lens-hook twin confirmed 23 Dec: G80 0x275416 (b.w 0x27444a, only caller; GX80 0x268668). USB sampling of its fields during AFC / AFS: its command slots never changed, so AF does not go through it (it is the old focus-nudge path); 0x1df5840+0x6d8 moved with focus actions (~50 writers, meaning unproven). MF ring position = 0x1dae392 (near 2035 / inf 0; AF does not move it); AF_PROBE logger (0c135e5) at 10 Hz: 0x1dae356 / 0x1dae358 swing with panning (gyro / pan rate, not AF). AF engine FOUND 23 Dec (static agent report + capture): struct 0x1df5840 (level +3, speed +6, lens max +8, dir +0), lens position under AF 0x20bad4e, speed fn 0x277acc with u16x8 tables 0x4eb40 / 0x4ea50 / 0x50aa0; lens command speed slot 0x20babbc+0x3f8. Video recording: 0x20bb144 = 5, AF at 30 fps, speeds 1-5 (stills 10-21). Live table test 23 Dec (service USB halfword writes, RAM only, reverts at power-off; control run with stock tables): doubling 0x4eb40 or 0x4ea50 changed nothing in video; doubling 0x50aa0 entries 0-4 raised video AF speed (level 1: 1 -> 2, level 2: 3 -> 4/5) = **0x50aa0 is the video AF speed table** (mode 0). The USB link drops during long samplers (needed a battery pull twice). Row BUILT 23 Dec: Focus > "AF speed (video)" Slow x0.5 / Stock / Fast x1.5 / Faster x2 (NOVA.CFG af_vspeed, default Stock), scales 0x50aa0 entries 0-4, guarded by entries 5-7 = 384/768/1536; test payload 9e5ac962, GX80 unchanged 53b9fd06. Camera 23 Dec: USB read with Slow set shows 0x50aa0 = 6 12 24 48 96 384 768 1536 (NOVA wrote it); FHD 30p recording with Slow: level 2 speed 3 -> 1, level 3 = 3 (stock level 2) = applied in the engine. Speeds are whole numbers, minimum 1: levels 0-1 are 1 in Stock and Slow, so Slow only shows on bigger focus moves. 4K clips (Slow vs Fast, panning) showed no clear lock-time difference. AF fps: 60 in FHD, 30 in 4K. VERIFIED in video 23 Dec (FHD 30p, tap near / far, sharpness per frame): Faster P1080509 focus pull 0.23 s (x3), Slow P1080510 ~0.5 s (x2); the sharp-focus peak lasts 1-2 frames on Faster, 3 on Slow (slower sweep). NOVA.CFG keeps af_vspeed. Done in test build 9e5ac962, not in a release yet. 23 Dec: widened to Slowest x0.25 / Slow / Stock / Fast / Faster / Fastest x3 (af_vspeed 0..5, default 2; table floor 3), payload 2e035557; camera 23 Dec: Slowest P1080512 pull ~0.9 s smooth, Fastest P1080513 ~0.6 s with 2-3 overshoots (slower lock than Faster). Follow-ups: less pulsing (static candidates in scratchpad af/pulse_report.md), rack focus: lens hook WORKS 23 Dec (RACK_PROBE build 7e6a5cd3, hook at 0x275416 -> rack_tramp, mailbox rack_in / rack_out): cmd 0x1f moved the lens 928 -> 1228 exactly in < 0.5 s; cmd 0x20 speed 1 moved 1228 -> 628 in ~0.6-0.9 s. Lessons: USB-only trigger impossible (fields wiped each frame); USB writes into a cache line the CPU writes get lost (split request / answer lines, clean+invalidate); 0x202bc64 bit 7 is a lens-info flag (constant 0x80), not busy. Ramp test 23 Dec (ac869638): 2 s / 5 s smooth pulls as plain moves each frame, no reversals, <= 8 units a frame, on target; owner: looks good. G80 Fn key bits measured: Fn1 0x80000, Fn2 0x20000, Fn3 0x10, Fn4 0x80, Fn5 0x4000, Fn11 (dial press) 0x8000; Fn11 = Fn table slot 10. Rack focus BUILT 7c8e375 (payload 11072acb): NOVA Fn function 'Rack focus' (hold >= 0.7 s sets A then B, short press pulls to the other point; touch Fn: taps set A, B, then pull), Focus > Rack focus time 0.5 / 1 / 2 / 3 / 5 s and movement Smooth / Linear, HUD RACK row 'A-B 2s' (hollow until both set). Also: NOVA Fn gains Fn11, Touch Fn10 now saves, AF point scope hold uses the measured G80 key bits. Rack focus camera-tested 23 Dec (32af8b6): hold sets A / B with notes, press pulls, RACK tag row, camera MF guide bar during the pull via 0x23b82a(1, 1) on the UI task, hidden 1 s after. Checked 24 Dec by the owner: pull while recording, Linear, touch Fn all work | Rack focus done; AF pulsing live test next |
| 3 | Card keeper: target card with its own LUT01.GX3 | DONE 23 Dec (camera, 1.0.13-alpha 8aa2ad83): silver with Live LUT EX03~1 (.cube) swapped to formatted gold holding its own LUT01.GX3 (TARGET, db869785); Copy NOVA? Yes: LUT01.GX3 byte-identical, Live LUT written as LUT02.GX3 (header EX03~1), NOVA.CFG lut=4 lutname=EX03~1 lutbase.LUT02.GX3=0; TARGET still listed, EX03~1 still selected | done |
| 4 | 4K 24p full width | DONE 24 Dec, camera-tested: Open Gate "16:9 full width" (4592x2584 -> 3840x2160, +11 % FOV) at 4K 24p (window patch) and 25p (rows to LVM 35, mode 10); 30p glitched, not offered. GATE tag 16:9 FULL, 16:9 guide frame, menu preview per choice (empty amber = choice does nothing). 3:2 always Crop | done |
| 5 | Later | Auto keep (background Keep NOVA; re-reads after playback, clashes with the webcam's use of the arena), top-left NOVA space | - |
| 7 | Power-off "!" line | DONE 24 Dec, camera-tested (try 4): with the region unlocked (0x40426 == 0) the camera shows a "!" at power-off; NOVA adds "Camera OK. Shown because NOVA unlocked 30p / 60p." under it (translated, 2 lines in F_MD on request of the owner, strips of 680x14 through spr_chip, straight into OSD0/OSD1 every tick). Detection: any of [0x3e056c0] / [0x1d8dd44] / [0x3dfce90] == 0x12 (full-screen mode). Tries 1-3 failed because the shift-form addresses were one hex digit short. Pixels only: no setting, no flash, the settings save runs as before. Research: scratchpad shutdown/report.md | done |
| 6 | Preview LUT / View Assist | DONE 24 Dec, camera-tested: Live LUT screen row View Assist (SET, then SET on a LUT; VIEW mark), LUT neutral axis -> 3 x 16-segment display curves (0x7c05646c..) + chroma gain 0x7c056418, display-only (Mono view -> colour clip, V-Log 709 view -> flat clip); off in playback (memory mode != 0x18, 0.8 s debounce) and while a NOVA menu is open; steps aside for night mode (hollow VIEW tag); firmware display-adjust store 0xfe9d0 nop'd while on (flicker fix). Hue twists of 3D looks do not survive. 24 Dec later (owner): option View Assist in playback (va_pb, default off; on = everywhere except a NOVA menu) with the tag column's VIEW row on the playback screen (HUD element flag pb, fixed at 8,56, shown while memory mode != 0x18), camera-tested: LUT and tag show in playback. Memory mode 0x23 for playback was a guess and wrong (unmeasured). PLAY on a Live LUT row sets / clears the view LUT (camera-tested); the playback tag stays on every DISP screen (camera-tested); German and Vietnamese menus checked on the camera, no cut-off labels | done |

Off the roadmap (owner 23 Dec): **save / restore camera settings** (restore always ends in a write of the camera's
settings flash; not worth the risk), **Camera menu theme** (hidden: its ~120 KiB image pool has no free RAM on the G80); **long .cube names** on copied cards: not a priority; **Thai, Arabic, Persian, Hindi** (the camera's other languages: Thai marks, right-to-left layout and shaping, Devanagari conjuncts; left for now) (NOVA's firmware file calls create 8.3 names only).
Done 23 Dec: no NEW badge on "NOVA on this card" (da005c4); item 3 (own LUT01.GX3 on the target card) camera-tested; frame guides kept in the camera's idle standby view (6566079, payload e411bdf5, camera-tested).
Open edge (code reading, untested): a Live LUT that is itself LUT01.GX3 and a target card with a different LUT01.GX3: the copy sees the name and writes nothing, so the target's LUT shows under the Live LUT slot (own file still kept).

## Parked: video quality ideas (29 Dec 2026, desk research only, nothing tested on the camera)

Parked by the owner on 29 Dec 2026 for a later stage. Raw video and 10-bit are ruled out (no Bayer buffer found, card ~12.5 MB/s, no High10 / HEVC path; output stays
H.264 High 8-bit 4:2:0). Plan when picked up: film group A first (no build), then decide which build
items are worth their hours, then one test build and one batched camera session.

**A. Camera settings, no build (about 1 h filming, tripod, 10 s clips)**

| # | Test | Expected gain |
|---|---|---|
| A1 | Texture Off vs High, 4K 25p, sky, ISO 200 and 1600 | sensor grain dithers away sky banding (offline sim: noise 0.6 code cuts banding 2.20 -> 0.07) |
| A2 | Luminance Level 0-255 vs 16-255, V-Log L film, high-contrast scene | ~16 % more codes |
| A3 | Ex. Tele Conv in FHD 25p / 50p, Off vs On, detailed scene | sharper FHD, less moire, tighter framing |
| A4 | Stock Hidden ALL-I 30p and FHD 24p 100M, detailed scene | baseline for B1 / B2 (QP, frame sizes) |
| A5 | HDMI recorder, if available | 4:2:2, no 100 Mbps codec limit (Live LUT likely in the HDMI picture, View Assist not) |

**B. Encoder tables (RAM only, revert at power-off; one setting at a time: on the GX80 a 125 Mbps 4K bitrate test (b18) left every recording stopping at once, through a power-switch restart and a byte-exact table restore; a battery pull cleared it, see feat.c br_apply)**

| # | Change | Address | Gain | Effort |
|---|---|---|---|---|
| B1 | ~~Double Hidden ALL-I 30p per-frame cap~~ DISPROVED 29 Dec: ALL-I 30p already writes ~99 Mbps (~400 KB a frame); see G80-4K-BITRATE.md section 6 206249 / 185624 -> 412498 / 371248 | 0x1d80bf0 / 0x1d80bf4 | ~49 -> ~99 Mbps (60p ALL-I already writes ~99 Mbps) | 2-3 h |
| B2 | ALL-I QP floor 20 -> 10, only if A4 shows QP pinned at 20 | 0x1d4c230 | more detail in ALL-I | 1 h |
| B3 | 4K B frames get the I/P quant matrix | matrices 0x1d66d34, 4K 25p 0x1d69034 | small gain on detailed scenes | 3-4 h |
| B4 | Flat-area QP (record t760, 4K 25p 0x1d811f4, meaning low confidence) and deblocking offsets; step 1 = `ffmpeg -debug qp` QP maps of existing clips, no camera | 0x1d811f4 | less sky blocking at the same bitrate | 2 h PC, then 4-8 h |

4K is at its ~96 Mbps ceiling on detailed scenes: table changes there only move bits around. Camera results 29-30 Dec (the ~500 KB per-frame limit, 120 Mbps for 30p, hangs at 132 / 144 Mbps and at 24p 120 Mbps, quality test build, Flat-8 shelved): G80-4K-BITRATE.md section 6.

**C. Image processing (test build)**

| # | Item | Evidence | Gain | Effort |
|---|---|---|---|---|
| C1 | Flat-8 curve: noise-matched full-range 8-bit curve plus a PC decode LUT | tone_install path (V-Log L / Linear looks are formula-built) | ~1.6x the codes of V-Log L, less banding when grading; same range | 6-10 h |
| C2 | Engine off: NR index 0 and sharpness gain 0 (below menu -5) | feat_ip_edit register image: NR +0x85c, sharpness +0x99a; MG_NR_BEYOND_MENU untested | finer grain, no halos, more real detail | 8-12 h with C3 |
| C3 | Register-image dump to the card after single setting changes | NR post block +0x834..+0x89a (builder 0x1d2c52) fields unknown | maps NR stages, maybe pedestal / i.Dynamic / i.Resolution fields | in C2 |

**D. Bigger projects**

| # | Item | Evidence | Gain | Effort |
|---|---|---|---|---|
| D1 | HDR video: alternate exposure per frame at Hidden ALL-I 50/60p, merge pairs on the PC (Magic Lantern HDR video) | per-frame gain + lines through 0x29e480 (NOVA sg_apply), camera-proven | +2-3 stops at 25/30p on slow scenes; ghosting on motion | 6-10 h |
| D2 | Oversampled FHD from 4K 1:1 readout, 24/25/30p (1 Jan: Video row "FHD" in the default build for 24p / 25p, see "FHD row: Standard / Oversampled") | open gate chain | ~+35-40 % FHD detail, much less moire | 10-16 h, open-gate-class risk |
| D3 | Auto ETTR on Smooth Auto ISO | no histogram / clipping address found yet | ~0.5-1 stop cleaner shadows | 8-12 h |

**Ruled out:** raw video, 10-bit, dual ISO (one sensor gain code per frame), 4K 50/60p (~300 Mpx/s pipeline),
higher 4K bitrate, 4K ALL-I, native V-Log L unlock (only a remote-menu id), temporal curve dither, in-camera
frame stacking (~12 MiB free RAM; stills: see "Image stacking for stills"), RAW burst as video (9 fps, ~45 frames), IBIS as anti-alias filter, UniWB
(WB gains are digital).

## Image stacking for stills (desk study 30 Dec 2026)

Desk study only. Nothing here was tested on a camera. A tester asked for a mode like the G9 High Resolution mode.
The G9 mode shifts the sensor by half a pixel between 8 exposures and merges them in the camera to an 80 MP file.
The G80 has no such mode. Tags: [manual] = G80 owner's manual, [strings] = text found in the G80 1.6 firmware,
[data] = table read from `program.plaintext.bin` (base 0x20000), [inference] = reasoned and not proven.

**What the G80 already does with several frames [manual]**

| Stock feature | Frames | Output | Use for stacking |
|---|---|---|---|
| Multi Exp. (Rec menu) | up to 4 | Overlay accepts RAW files. RW2 output of the result is expected and unconfirmed | Auto Gain ON adjusts the sum to a normal exposure. That amounts to an average of up to 4 frames [inference]. No alignment, so it needs a tripod |
| HDR (Rec menu) | 3 at different exposures | JPEG only | Has Auto Align. It merges for range and does not average equal frames |
| iHandheld Night Shot, iHDR (iA), Handheld Night Shot (Scene) | burst, count not documented | JPEG only | Averages a handheld burst. Only in iA / Scene modes, so no manual exposure control |
| Focus Stacking, Light Composition (playback of Post Focus / 4K Photo) | 4K frames | 8 MP JPEG | Picks the sharpest or the brightest pixel. Neither averages |
| Long Shtr NR | 1 picture + 1 dark frame | set Quality | Dark-frame subtraction. Not a stacking engine |

**Options**

| Option | Needs from the firmware | Evidence found | Risk | Effort | Expected gain | Verdict |
|---|---|---|---|---|---|---|
| (a) Sensor-shift high resolution through IBIS | A command that moves the stabiliser stage by a set fraction of a pixel (pixel pitch about 3.8 µm, half a pixel = 1.9 µm) and holds it during the exposure. A capture sequence of 4 or 8 frames. A merge, which the camera cannot do (see b), so the frames would still go to a PC | No pixel-shift or high-resolution text or setting name anywhere in the firmware (high confidence that the mode does not exist). The stage has two X actuators and one Y actuator with Hall position sensors: service texts `BIS DRIVE X1 / X2 / Y`, `BIS POS X1 / X2 / Y`, `HALL GAIN / OFFSET / CORNER` in postboot1 (file offset 0x35cb3c on) [strings, high]. Factory test logs `A:\gyro_yaw.txt`, `A:\gyro_pit.txt`, `A:\BI2_10Hz.txt`, `A:\BI2_2Hz.txt`, `A:\fRes_NG.txt` at 0xd47ec4 in postboot2 point to a routine that drives the stage on command [inference, low]. Its code was not located: no pointer to these strings was found. Module names `bis_cpu1.c`, `sync_cam_bis.c`, `bis_adj.c`, `IS_Sub.c` exist only in stale flash blocks without usable addresses. The name `bis_cpu1.c` suggests the control loop runs on the second CPU core [inference, low]. The block at 0x1dae320 (0x4c bytes, copied near 0x210054) that holds the gyro words 0x1dae356 / 0x1dae358 is a status snapshot and not a command path [data, medium] | Driving the stage outside the stabiliser loop is untested ground. Position accuracy of 1.9 µm open to the user is unproven. A crash in the loop needs a battery pull | 40-80 h before the first usable frame, outcome uncertain | At best the G9 result: about 1.3-1.5x linear resolution and full colour per pixel. Hand tremor already gives random sub-pixel shifts for free (option c) | No. The shift itself adds little over a handheld burst and the merge has to happen on a PC anyway |
| (b) In-camera averaging of N frames | A full-size raw or YUV buffer that NOVA may read, 32 MB or more of work memory for a 16 MP sum, and a way to hand the result to the RW2 / JPEG writer. Or: the camera's own Multi Exp. engine with its limit of 4 raised | The engine exists in stock form: Multi Exp. with Auto Gain combines up to 4 frames at normal brightness [manual, high]. Its code, the limit of 4 and the gain step were not found [not found]. Stills pipeline module names (`img_seq_create_raw2yc.c`, `raw_drv.c`, `img_fru_tnr.c`, `movie_shot_buff_slr.c`) exist only in stale flash blocks: the names are known, the addresses are not. A pool table at 0x8109b8 lists image memory of 118-226 MB at 0x17800000 and 0x20000000 [data, meaning low confidence]. No allocation call for these pools is known. NOVA's own free RAM is 43.6 KB. No Bayer buffer address is known (same gap as raw video). Still register images sit at 0x32d4778 (G80-PIPELINE-STUDY.md) but those are settings and not pixels | Writing into firmware-owned capture buffers during a still sequence can corrupt pictures or hang the camera. A raised frame count may overflow or lose bits in the sum (accumulator width unknown) | 20-40 h to find the Multi Exp. path and test a higher count. A NOVA-owned merge is not realistic | N frames give sqrt(N) less noise: 4 frames = 2x SNR (about 2 ISO stops), 8 = 2.8x, 16 = 4x. Stock Multi Exp. already delivers the 4-frame case | Not now. First test the stock 4-frame average (30 min, no build). Raising the limit is a later research item |
| (c) Burst in the camera, stack on a PC | Nothing. Stock burst: H = 9 fps mechanical or 10 fps electronic shutter, 45 or more RAW frames in one burst [manual] | The G80 has no low-pass filter and writes 12-bit RW2. Free tools read RW2 through LibRaw: Siril (align, average with outlier rejection, 2x drizzle), Hugin `align_image_stack` with an average in ImageMagick or GIMP | None for the camera. Moving subjects ghost unless rejection is on | 2-3 h for a tested guide with example files | Noise: sqrt(N) as in (b), 16 frames = 4x SNR (ISO 3200 looks like ISO 200). Resolution from a handheld burst with 2x drizzle: about 1.2-1.5x linear with 8-16 sharp frames, and no moire or demosaic artefacts. A 4K Photo burst (8 MP, 8-bit H.264) stacks too but starts from much less: use RAW burst | Yes. Recommended |

**Recommendation**

Option (c) gives the tester the G9-style result today without firmware risk. Options (a) and (b) both end in a PC
merge or in the stock 4-frame limit, so neither justifies its hours now.

Guide draft for (c), to be checked with real files before it is published:

1. Quality RAW, drive mode Burst H, Shutter Type electronic (no shutter shock, no shutter wear), AFS or MF, fixed ISO and white balance.
2. Handheld for more resolution: stabiliser on, 8-16 frames, shutter speed fast enough for a sharp single frame. Tripod for noise only: 4-16 frames.
3. On the PC: Siril, register on the whole image, stack by average with rejection. For resolution use drizzle 2x on the undebayered frames.
4. Sharpen the result. A stacked file takes more sharpening than a single frame because its noise is lower.

Next steps, in order:

1. Camera test of stock Multi Exp. (tripod, Auto Gain ON, 4 exposures, Quality RAW, ISO 3200): check that an RW2 is written and that its noise is about half that of a single frame. This settles what the camera can do without NOVA.
2. Shoot one 16-frame RAW burst handheld and one on a tripod, stack both in Siril, measure noise and resolution against a single frame, then write the tester guide from the measured numbers.
3. Only if the owner wants more than 4 frames in the camera: locate the Multi Exp. path (start from the Multi Exp. menu item and its Auto Gain setting byte in the settings block) and the frame-count check.

Not found, stated plainly: any IBIS position command, the Multi Exp. / HDR / night-shot merge code, the frame count
of iHandheld Night Shot, a stills raw buffer address, an allocator for the large image pools.

## Roadmap (history: 20 Dec 2026, after 1.0.10-g80-beta; updated 22 Dec)

Agreed with the owner; order is a proposal. Estimates are coding time plus one camera test.

**Done since 1.0.10, released in 1.0.11-g80-beta (21 Dec)**

| Item | State |
|---|---|
| Own files on new and formatted cards | Keep NOVA for swap/format carries `LUTnn.GX3`, `LOOKnn.GXL`, `NOVACSnn.BIN` and `LUTS\*.cube` (16 MiB, fit what fits). Camera-tested: Keep NOVA, then Format, gave every file back byte-identical (long cube names come back as their 8.3 name). Folder create = fs_mkdir 0x1eb15a; its return value and fs_is_dir are not trustworthy, the write is the check |
| Plain copy (no Keep NOVA) | Also writes the Live LUT, if a card LUT, as `LUTnn.GX3` (camera-tested: V-Log .cube, base kept after a restart) and the looks (`LOOKnn.GXL`, untested) |
| HUD style Nova / Native-like | Settings > HUD style (default Native-like). Native-like: one column of white tags at the left, LOOK / LUT / GATE / SYNC, only as wide as the text, top centre when the left is full; camera-tested (4:3 next to the frame line, 16:9 at the edge). Nova: the LOOK / LUT pill top centre. Both styles share the GATE row ("4:3 · 2.3K", "CROP 1.1×", hollow "PAUSED"; the reason for a pause shows 3 s in the middle) and the SYNC row (hollow = on, not holding); the two-line / compact Open gate tags and the Hz tag on the shutter are gone. Open gate tag setting is On / Off. A shutter wheel turn Synchro holds back shows "Shutter held: Synchro 50Hz" (2 s). GATE short text, pause message, SYNC both styles: untested |
| Tag column steady | Camera-tested 21 Dec (62f4e4d): no blinking after a Rec Quality change, top-left icons never covered. Cause (firmware 0x942fce / 0x943394): a live-view frame is swap, draw, swap back; the standby OSD buffer is never repainted and kept the picker's panel, NOVA checked against it and gave way every frame. Fix: the column mirrors itself into the standby buffer at the frame-begin swap, never draws over a foreign pixel, gives way only after 0.3 s, moves only when a new spot is found twice. Screen edge in every picture shape (b2dea92, bdf3b8c): the camera's frame line (2 px, 0x6c6c6cff, found by g80_find_line up to x 160) is background for the column only; owner 21 Dec: 4:3 consistent, 1:1 photo acceptable for now |
| Live-view messages | One rule for every message (open gate reason, Shutter held, card keeper, warnings): one fixed spot (centred, y 290; the tag column stays above y 280), 3 s, the same text at most every 5 s, on top of everything, also in clean view; only the camera's menu and playback hide it. Fixes the column vanishing / duplicating while a message showed. Camera-tested earlier build: Shutter held works; this build untested |
| EV/ISO readout steady | Camera-tested 21 Dec (3ac307f): no more yellow/red flashes. Cause: the compositor read a one-buffer sprite while the task was redrawing it (outline in renderer byte order read as red); the sprite is now skipped for that frame |
| Smooth ISO Auto transition speed | Exposure > Auto transition speed Slow / Normal / Fast / Very fast (c8c162d); "Manual transition time" renamed. Eased start and soft landing, with the meter's 8-frame lag taken off the error (935708f). Camera-tested 21 Dec: works |
| Synchro Scan half press | Half press (AF reads the sensor at ~240 fps) gave a broken frame and a "242 Hz or more" warning; frames 1/hz does not fit while the button is pressed (+300 ms) go to the camera (0a24ce9). Camera-tested 21 Dec: fixed, the warning was seen once for one frame |
| Installer key-block check | Verifies only the 64 key bytes (neighbours are volatile), 5ce2615; stored block hashes relabelled (be3cd4d). Confirm on the next live install |
| Tag column while recording | Goes top centre (timer and red card icon fill the left); y bound lowered to 388 where the message spot allows, no change seen. Owner 21 Dec: acceptable |
| Flicker-safe shutter wheel | Synchro Scan > Shutter wheel: Locked / 50 Hz mains / 60 Hz mains (b3432f4, 7c8412d). The rear wheel steps Synchro through 1/100, 1/50, 1/33, 1/25 (60 Hz: 1/120, 1/60, 1/40, 1/30); at the ends "Fastest / Slowest flicker-safe" shows; EC wheel Rear moves to the front. Camera-tested 21 Dec: works |
| Synchro Scan not cut to a frame | NOVA cut Synchro to one readout frame (GX80 code), so FHD / 4K 30p (60 fps readout) allowed only 1/60 and faster. The camera itself exposes up to 1/fps; without the cut 1/50 and 1/33 in FHD 30p were clean and flicker-free (3e79769). The "Hz or more" warning is gone. 1/33 and 1/25 in 60p: owner 22 Dec, works |
| Languages on the G80 | Arena moved to the postboot1 0xFF tail (66f7e95, other session). Camera-tested 21 Dec with upstream 1.3 NOVALANG.BIN: Deutsch works. Strings added since 1.3 stay English until mklang runs (needs its font) |
| Shutter section: Camera / Angle / Synchro Scan | Video > Shutter (3f85181, agreed 21 Dec). Angle holds 45 / 90 / 172.8 / 180 / 270 / 360° in every MP4 frame rate through the Synchro engine (fps from the Rec Quality code, hardware map 21 Dec; AVCHD: "MP4 only"). Flicker-safe (Off / 50 / 60 Hz mains) gives the nearest flicker-free angle, or the stepping wheel in Synchro Scan mode. Rear wheel steps angles, locked while recording; tag row ANGL 180°. Camera-tested 21 Dec: works great; 360° at 50p / 60p works (owner 22 Dec) |


**Done since 1.0.11 (not released yet)**

| Item | State |
|---|---|
| Card keeper: language file (22 Dec, 93f2c01) | A card NOVA fills by itself gets the language in use as a one-language NOVALANG.BIN (header + the block from RAM, only if intact). Camera-tested 22 Dec: Nederlands, 6,972 B, block byte-identical to upstream. Also: gen/mklang.py runs on Windows (NOVA_NOTO_DIR, 44d4951); en.txt has 923 strings, ~157 new ones untranslated |
| Translations 85-89% (22 Dec) | All 9 languages: fork strings and old help lines machine-translated (=?, 306153f, 13d66b7), camera menu names from the G80 firmware string tables (7545378, exact wording; osdover 0x2df340 + lang * 0x818c). Rest = values, brand names, debug text. NOVALANG.BIN 367,568 B (ru block 94.6 KB, arena 207 KB). **Next G80 release must ship developer/out/NOVALANG_G80.BIN (gen/mklang.py --g80) renamed to NOVALANG.BIN; plain out/NOVALANG.BIN is the GX80 file (Barlow glyph packs, no ja / zhs / zht / ko / vi).** Camera-tested 22 Dec (Nederlands): perfect |
| Camera ISO icon shows the real ISO (22 Dec, 4318b56 + this) | While Smooth ISO runs, the bottom-bar ISO icon (AUTO or your setting) shows the ISO NOVA runs at, rounded to the camera's nearest step. Hook: BL at the icon getter's exit pb1 0x9e98a0 (strh.w ip,[r5]) -> iso_tramp swaps the icon id (table pb1 0xb4bd1e), screen 0x1001 only; repaint through the AE dirty bits 0x1f67e6(0xff), at most every 150 ms. Q.MENU and the ISO setting screen keep your setting. The SET dim stays only as the fallback when the hook is refused. Camera-tested 22 Dec (iso1 constant 20000, iso2 real ISO) |
| EVF: frame guide, darkening, safe area full size (22 Dec, 4318b56) | The camera's GUI pass draws in 512x384 units in the EVF; NOVA's guide rects are now scaled x 64/45, y 8/5 there. Camera-tested 22 Dec |
| 9 more languages (22 Dec, f5b2160) | Svenska, Dansk, Norsk, Čeština, Magyar, Română, Türkçe, Українська, Ελληνικά: machine-translated (needs-review) + camera names from firmware, 80-83%. NOVALANG.BIN 782,212 B, 18 languages, largest block ru 94.6 KB (G80 arena 146 KB). Camera-tested 22 Dec: all switch |
| Camera test round 22 Dec | Works: GATE short text + pause message, SYNC row, Shutter held in clean view, Greek labels, Colour mixer (hue per colour), Tone tuner, Look colour, Texture (4 open gate clips high -> off: detail/noise 11.7 -> 6.4, 1.8x, measured on the PC), ISO Auto max. (video), card keeper: NOVA + files copied message, write-locked card, blank card, card pulled mid-copy. ISO Auto max. (video) list now ends at 6400 on the G80 (owner: more choices than the camera supports). Min. shutter speed: still not working |
| Language arena probe: PASS (22 Dec) | KP_PROBE build db616bf1 (test only, CUBE_CACHE 7 to fit): 848 samples, 146 s with recording, playback (memory mode 0 / 2) and a card out / in: pb1tail (0xcec400..0xd1fff8) never changed; RAM image = card file except the loadmark. Wi-Fi not covered |
| RAM: 43.6 KB free (22 Dec) | .cube cache 9 -> 7 on the G80 (7a7e45b, 3.3 KB); message / EV sprite to .g80hi 0xd10000, the top of the postboot1 tail (d1f228c, 38.7 KB; language arena now 142 KiB). Payload end 0x90d5b4. Camera-tested 22 Dec (f06a07e0): EV readout, messages, Russian, 10 .cube LUTs incl. 8th-10th: all fine; emulator 35/39 (baseline) |

**New features**

| Item | What | Estimate |
|---|---|---|
| Auto keep (proposal) | Keep NOVA prepared in the background (live view, idle), so a swap or format without preparation still carries everything. Costs card reads after each playback visit (the arena is overwritten there) and conflicts with the webcam's use of the arena | 1-2 h, needs RAM |
| Top-left NOVA space (owner idea, 21 Dec) | Option: NOVA takes over the camera's mode / Photo Style icon corner (top left) and shows mode and colour profile small in its own column; saves space. Later |  - |
| Film/LUT tag styles C and D | Parked (owner 21 Dec: Native left-aligned covers it) | - |
| Card keeper messages visible | "NOVA + files copied", "Ready…" were not seen by the owner; now that messages show on top and in clean view, check whether they appear; if not, they fire while the HUD is hidden (card swap / playback): queue them until live view | camera test, ~30 min if needed |
| Long cube names | Copies keep the 8.3 name (CINEMA~1.CUB); needs the firmware's long-name listing | unknown |
| AF tuning | AF speed / sensitivity for video; next step a live RAM diff AFS vs AFC (see g80-af-tuning notes) | unknown |

**Fixes and checks**

| Item | What | Estimate |
|---|---|---|
| Card keeper edge tests | Card pulled during a copy (must retry); write-locked card (fails cleanly); Keep NOVA then swap to a blank card; exFAT card (> 32 GB) folder create | 20 min test |
| Untested rows | None left (Live LUT long-list scrolling: owner 22 Dec, works). Auto level control off: hidden on the G80 (owner 22 Dec: F3 tone test, NOVA's byte changed nothing; the camera has its own Mic Level Adj. / Limiter) | camera test |
| Clean-view guide lag | Going into clean view, the frame guide / darkening took ~1 s to catch up. Owner 22 Dec (later builds): works | done |

**Done since 1.0.11, 22 Dec (not released)**

| Item | State |
|---|---|
| Boot / standby flashing (6ed849a, 70a2312) | Tag column shows once its text, size and band claims are quiet for 800 ms (once per power-on); the chip mirrors into the standby buffer like the column; own-mode darkening fills from the swap hook. Guide-line gaps beside the EV/ISO readout fixed (`behind()` no longer hides under-pieces). Camera-tested 22 Dec: readout steady, darkening complete in the slimmed record screen, column steady at boot and during "NOVA + files copied", bottom guide line complete |
| Own LUT kept through Keep NOVA + Format | Camera-tested 22 Dec: LUT01.GX3 (COOL) byte-identical after the format, 10 cubes kept |
| False colour (NOVA Fn action) | Camera-tested 22 Dec: works |
| About shows the NOVA version (c2fdfd1) | The NOVA row read the default "slim 1"; it now formats NOVA_G80_VER (nova_ver.h). Camera-tested 23 Dec: "1.0.12-g80 beta" |
| Camera menu theme hidden on the G80 (c2fdfd1) | Owner 23 Dec: row hidden instead of greyed SOON; its 120 KiB image pool has no free RAM home (built at 16 bytes). Camera-tested 23 Dec: row gone. Port notes stay in the Soon table below |
| Min. shutter speed hidden on the G80 (d0617ef) | Owner 22 Dec: the camera has its own Min. Shtr Speed; NOVA's row is hidden and its value forced to 0 on the G80 |
| Exposure offset adjust (d0617ef + this) | 22 Dec: the EC hook gets metering code 5 in P / Multi, not 0-2, so no offset was applied. Codes >= 3 now map from the camera's Metering Mode (cfg+0x1e: 0 spot, 1 multi, 2 centre). Camera-tested 22 Dec (de847779): Multi +6 took Bv 973 -> 717 (exactly 1 EV); photo 1/60 -> 1/40 at ISO 3200 (dim scene, at the Auto ISO ceiling, so 0.6 EV got through), JPEG mean 70 -> 96. Proven 22 Dec, same scene, 1/60 f1.7: Multi 0 ISO 500, -6 ISO 250, +6 ISO 1000 (exactly -1 / +1 EV in the photo). Then (agreed 22 Dec, d116c75..7d6fe15): the live view shows the offset and it applies to video in Creative Video P/A/S (the EC helper 0x29a89c's four callers 0x29b22c / 0x29b23e / 0x29e866 / 0x29e8a0 go to ev_stub, + the offset of the camera's Metering Mode); tag column row EXPO ("+1/3 EV"), hollow when the camera takes no EC (M, Creative Video M); no toast on these rows; a saved offset acts from power-on regardless of Apply at start-up. Camera-tested 22 Dec (2e87285c): EXPO at boot, live view darker / brighter in P, video clips -6 / +6 differ, hollow in Creative Video M: all work. Test rows removed; the page keeps Camera metering and Offset in use |

The "Soon" table below lists the larger ports (camera menu theme, hidden until it has a RAM home; settings save / restore, native ISO display).

## Firmware 1.61 (loader3 confirmed, loader1/2 unreachable, paused 22 Dec)

1.61 is 1.60 recompiled (code moved +0..+144 B, +128 B net; only functional change is a per-camera Wi-Fi
default password for 2025 EU/UK rules). Every NOVA firmware address (~700) remaps cleanly. The one open
question was the boot loaders: if a 1.61 body's loaders differ from 1.60, anything built on 1.60 could fail
to boot, and a bad flash can't be undone by pulling the card.

A G85 tester (GK, Mar 2025, V1.61/0x0161) ran the read-only `HANDOFF-1.61-loader-capture.md` kit. Capture
in `firmware/preserved/g85_v161_loaders/` (outer + inner SHA verified, 0 gaps, 0 recoveries, 0 PII hits);
analysis in that folder's `FINDING.md`.

- **Resident loader3 is byte-identical to 1.60** (RAM `0x0`, 40960 B, diff = 0 vs
  `firmware/preserved/g80_decrypted/loader3.plaintext.bin`). The final-stage loader does not change in 1.61.
- loader1 (4 KB) / loader2 (32 KB) are earlier-stage, not resident at RAM `0x0`. A second read-only capture
  (22 Dec, `flash_probe_2/`) dumped `0x40c00000..0x40c30000`: it is **live working RAM, not flash** (content
  changes within one session, low entropy, mostly 0x00-0x04) and holds no loader (no vector table, no
  64-byte chunk of 1.60 loader1/2/3). The earlier guess that loader1/2 live there was wrong.
  `0x40000000` = all zero. loader1/2 stay **unconfirmed**; the read-only service read may not reach the
  loader flash copies at all. Only a hardware read of the flash chip would settle them.
- Tester body is GK (China market), area code `0x107`. The per-camera Wi-Fi password path is gated on
  `0x109` / `0x12d`, so on this body it most likely never runs (inferred, not traced).

Verdict: loader3 identical removes the biggest unknown, but loader1/2 can't be confirmed with read-only
tools. Any 1.61 flash carries that residual risk; it is the owner's decision, with the risk stated to the
tester. Paused 22 Dec.

Package path (22 Dec rethink): a Panasonic 1.61 `.UPD` is NOT required. The `key` + `loader6` packages are
built from an official firmware `.bin` (we have 1.60 `G80__V16.bin`), re-signed with the project P-256 key;
the 1.61 body accepts them via the RAM pubkey swap + project signature + MC361 AES-5 key + a version-word
bump. Flashing a 1.60-built package onto a 1.61 body is a downgrade-by-flash: the body becomes 1.60 running
NOVA (1.61 adds no photo/video features; it loses only the per-camera Wi-Fi default password and settings-
copy format). Open for that path: bump the package version to accept on an 0x0161 body (0x0160->0x0161 is
not > installed; needs 0x0162), and confirm the pubkey RAM-swap address on 1.61 (shift map: `.data`/`.bss`
did not move, so likely unchanged). loader3 identical is the safety basis; loader1/2 remain unconfirmed.

When a 1.61 profile is created (copy of g80-v1.6): it must carry the same JP DMC-G8 entries added to
g80-v1.6 in dfcfb53 (identity.models "DMC-G8", card_names, also_named/search) — G8 1.61 file name likely
`G8___V161.bin`-style, check the Panasonic JP page. No 1.61 body is flashed until the package path + owner
approval are in hand.

## Soon (portable, not ported yet)

| Feature | What is missing | Estimate | Notes |
|---|---|---|---|
| Camera menu theme | Found by content in live G80 RAM: palette `PAL_SRC` 0x6f6a00 (verified live), descriptor 0x6f6f00 (320 colours; the GX80 has 303, so colour indices need checking), widget tables `WTAB_LO` 0xb1f4ec / `WTAB_HI` 0xb213ac (same 0x1ec0 gap as on the GX80). Still open: `SET2`/`SET3` pointer tables, the renderer RAM `PAL_CUR`/`PAL_LIVE`/`PAL_LIVE_PM` (needs a normal-mode RAM read on the camera), and 13 layout code patches in postboot1. The G80 orders that code differently, so each patch site needs finding by hand (for example, the stock word for v1.2 0xa588c4 is at G80 0xa31092, not the portmap's 0xa3107e). Plus a RAM home for the 120 KiB image pool. | ½–1 day left | Plan: port the colours first, then the layout patches. The pool cannot go in high RAM: that space is live firmware in normal mode. |
| Save / restore camera settings (with Check file, Delete file) | The layout of the settings block the camera saves to flash. Check file and Delete file act on the saved file, so they wait for this | ½–1 day | The block is written to flash, so test carefully. |
| 4K 24p full width (menu row "4K 24p"), Open gate, Ultraviolet | The camera's own 4K 24p (Rec Quality) already works on the G80 without NOVA. The NOVA row adds only the full-width (uncropped) readout, which is what is missing here. The G80 has native 4K 24p, including 24.00p (encoder table in RAM at 0x1d89cfc.., w7 = 4). What is left is full width (no crop) and the 4:3 open gate. Settings fields read live on 14 Dec: Rec Quality S+0x276 (4K 24p = 0x2d, FHD 30p = 0x14, saved copy 0x400fe), Aspect S2+0x3c6 (0x100 = 4:3, 0x300 = 16:9), Rec Format S+0x1f8 (5 = MP4, 0 = AVCHD). Matches on the G80: sensor window movw 0x14321e..0x14323a (byte-identical), 4 timing words. Still missing: the key -> engine mode mapping. The G80 has no (key, mode, mode) table: not in any image, and not in live RAM 0xb60000..0x1200000 (read 14 Dec). Postboot2 loads at 0xd20000 like the GX80, but the G80 replaced the GX80 lookup at pb2 0x2be44 with different code (twin area pb2 0x2b4fc), so this needs decompiling the G80 movie-key path, the timing and LVM rows (the G80 has extra rows, so the indices shift), and 6 code sites that map to unrelated code. The build refuses to patch (commit 6d1b837). | 2–4 days, with several camera tests and some crash risk | Upstream PRs #18, #20 and #29 (GX85 open gate) become usable once these are found. |
| 4K bitrate (experimental) | Encoder tables | — | Low priority. On the GX80 (b18, 125 Mbps) every recording stopped at once afterwards, until a battery pull; cause unknown (w17 = 3 / 4 suspected). |

## Open gate port map (18 Dec 2026, offline map; working chain tested on the camera, see "Open gate limits")

G80 keys are not mapped by code: a key record table at 0x5363f4 (0xbb rows of 64 bytes: +0 key, +4 class, +8 rate code
0 = 23.976 / 1 = 29.97 / 2 = 59.94 / 5 = 24.00, +0x24 size class 6 = 4:3 / 8 = UHD / 9 = FHD, +0x30 / +0x34 engine mode,
+0x38 tag) read by 0x24d710 and accessors 0x24d78e..0x24d822. Most open gate changes become data patches.

| GX80 v1.2 | G80 1.6 | Confidence |
|---|---|---|
| aspect 0x36bc7a | 0x33461a (ids +5) | verified |
| capture window 0xfa7fa | 0x1289d2 | verified |
| sensor window movw 0x1091fa / 0x109200 / 0x10920a / 0x109216 | 0x14321e / 0x143224 / 0x14322e / 0x14323a | byte-identical |
| capture width 0xf97a4 / height 0xf98dc | 0x12793e / 0x127ace | verified |
| qid -> key 0x32b508 (qid 0x28 -> 0x79) | 0x2cf1b6 (qid 0x2d -> 0x79), function 0x2cf080 | verified |
| key 0x94 (3328x2496 24.00p, mode 41) | key 0x96 (row 0x536db4, "FB") | structural |
| key 0x94 at 23.976 (patch 41 -> 46) | key 0x97 (row 0x536df4, mode 46), native | structural |
| key -> mode lookup pb2 0xd4be3c, table 0x1037a3c | pb2 0xd3e7f4 -> 0x24d822 -> record +0x30 / +0x34 | verified |
| "pro" range 0x2d734a (AAC) | class word 0x536db8 3 -> 1 (0x536df8 for 0x97); predicates 0x24dac0.. | structural, effect a guess |
| camera id 0x280a00 (0xb -> 0xd) | 0x2975be | structural |
| row 14 LVM / fps 0x6b5a28 / 0x6b5a2c | 0x6f8508 (34 -> 36) / 0x6f850c | verified data |
| LVM 35 arrays | LVM 36: 0x6f8734 / 0x6f87d4 / 0x6f8848 / 0x6f8994 / 0x6f8ad4 | verified data |
| sensor mode 9 | mode 10 (GX80 modes 6..9 = G80 7..10) | verified |
| timing row 21 0x6ba8d0.. | row 22 0x6fd560 / 64 / 68, terminator 0x6fd56c == 0xb | verified data |
| record 0x6ba75c, subtables 0x6ba4b4 / 0x6ba2c0 | 0x6fd3e0, 0x6fd138 / 0x6fcf44 | byte-identical |
| mode 1 / mode 9 descriptors 0x6b8d44 / 0x6ba450 | 0x6fb928 / 0x6fd0d4 | verified |

Also native: keys 0x7d "QS4" (mode 41) and 0x7e "QS3" (mode 46), class 1, size 6 (4K Photo 4:3 24p?). On the GX80 a 4K Photo
key stopped after ~4 s. Still to port: the 4K Photo drive check (v12 0x2b19bc, S+0x170) and the c24 full-width sensor set.

Acceptance (issue frxncyyy/nova#40: a squeezed 16:9 is not open gate): same scene, tripod, native 4K 16:9 vs open gate.
Pass only if a round object stays round (ratio within 2 %), the open gate frame shows scene above and below the 16:9 edge
marks (expected ~30 % more height), at least the same width, and the file is 3328x2496, SAR 1:1, steady fps, full length.

## Open gate limits (18 Dec 2026, tested on the camera)

Working now: 4:3 at 24p. The sensor reads 4128x3096 (crop 1.11 against the full 4592x3448), and the file is 3328x2496.
Clip P1080217 had all 132 of 132 frames clean.

25p and 30p (19 Dec 2026, tested on the camera, then removed): the camera's own key 0x95 (3328x2496, engine modes
0x1f/0x20, the 4K Photo 4:3 30p readout 3568x2676) records clean 4:3 files at 29.97p (P1080256) and, after a 25p/50p
start, 25.00p (P1080272): the key table has no 25p rows, rate code 1 becomes 25.00. But that readout is narrower than
native 4K 30p (about 80 % of its width, ~106 % of its height: P1080276 vs P1080277, same scene), so it is a 4:3 crop,
not open gate, and it was taken out. Open gate means at least the native 4K width plus more height. At full detail
(~300 Mpx/s) only 24p has room for that; native 4K 30p already uses almost all of the throughput. 25p might fit 3:2
(~4128x2752) and 30p only with a reduced whole-sensor readout.

Full-sensor test (full1, FHD 30p with the 4:3 raw branch): the FHD readout covers a 16:9 strip, so a 4:3 window from it
is a crop of ~1.28 (P1080274 vs P1080275), not the whole sensor.

Before recording, the 4:3 live view reads about 4030 px of the sensor width (measured: clip P1080267, an edge on the
preview border sat 6 % inside the frame). 24p records 4128 px, at least what live view shows, so it needs no border
(the 30p crop needed one at 88.5 %).

### Sensor area, readout and file per mode (19 Dec 2026)

Whole sensor = 4592x3448 (15.8 Mpx, the photo area). Crop = sensor width / width used. "Captured" is the real detail;
a file larger than that is upscaled.

| Mode | Sensor area used | Captured (read) | Output file | Crop | Status |
|---|---|---|---|---|---|
| Photo (reference) | 4592x3448 | 4592x3448 | 4592x3448 | 1.00 | stock |
| Open gate 4:3 24p | 4128x3096 | 4128x3096 (12.8 Mpx) | 3328x2496 (downscaled) | 1.11 | works (P1080217) |
| 4:3 crop 25p (removed) | 3568x2676 | 3568x2676 (9.5 Mpx) | 3328x2496 (downscaled) | 1.29 | recorded clean (P1080272), not open gate |
| 4:3 crop 30p (removed) | 3568x2676 | 3568x2676 (9.5 Mpx) | 3328x2496 (downscaled) | 1.29 | recorded clean (P1080256), ~80 % of native 4K 30p width: not open gate |
| 4K Photo 4:3 30p | 3568x2676 | 3568x2676 | 3328x2496 | 1.29 | stock |
| Stock 4K 16:9 24/30p | 4128x2322 | 4128x2322 (9.6 Mpx) | 3840x2160 | 1.11 | stock, measured (P1080278/279) |
| Stock FHD 16:9 | ~4592x2583 (whole width) | ~1765x993 (reduced ~2.6x) | 1920x1080 (slightly upscaled) | ~1.00 | stock, estimated |
| Full Sensor 4:3, 4K file (up to 1.0.22; removed 1 Jan 2027) | 4592x3444 (whole, 2x2) | 2296x1722 (4.0 Mpx) | 3328x2496 (upscaled 1.45x) | 1.00 | worked 24/25/30p (P1080344..354); replaced by the row below |
| Full Sensor 4:3 (default build since 1 Jan 2027) | 4592x3444 (whole, 2x2) | 2296x1722 | 2296x1722, not scaled (2304x1728 coded = 144x108 MB, crop in the SPS) | 1.00 | camera-tested 1 Jan: records and plays in the camera at 24p / 25p / 30p (P1090679 / 682 / 683) |
| Full Sensor 16:9 (Open Gate 16:9 full width + Image Area Full Sensor 2.3K) | 4592x2584 (whole width, 2x2) | 2296x1292 | 2296x1292, not scaled (2304x1296 coded = 144x81 MB, crop in the SPS) | 1.00 | built 1 Jan 2027, NOT camera-tested |
| Crop 4:3, Native | 4128x3096 | 4128x3096 (12.8 Mpx) | 4128x3096 (258x194 = 50,052 MB, 1.38x the ~36,300 MB limit) | 1.11 | parked with Full Sensor Native (same encoder blocker) |
| Full 4:3, FHD file | 4592x3448 | ~1765x1324 | 1440x1080 (downscaled) | 1.00 | planned, least useful |
| Full sensor, full detail 24p | 4592x3448 | 4592x3448 (380 Mpx/s) | - | 1.00 | tears (og15) |

Native research (19 Dec, firmware only). YUV size switch 0x18d838: index (struct +0x2bc) -> {w,h} at r1 and an aspect
pair at r2: 0 640x480 {320,240} (case 0x18d8b8), 1 1280x720, 2 1920x1080 (default), 3 3840x2160 {416,240}, 4 3504x2336
{352,240}, 5 3328x2496 {320,240}, 6 2880x2880 {240,240}, 7 4096x2160 {448,240}. The pair is the display aspect
(320:240 = 4:3). Jump table bytes at 0x18d862; open gate already repoints index 3 (0x18d864 043b -> 143b). Native
plan: repoint index 3 to the 640x480 case and patch its two movw immediates (0x280 -> w, 0x1e0 -> h); its aspect pair
is already 4:3. Callers: 0x18d9da, 0x18e25a. Key table entries (0x40 B, e.g. 0x536da8 for key 0x96) carry no width /
height, only a size enum (+0x30), bitrates and class. Open: buffer sizes (Full Native 2304x1728 is smaller than
3328x2496, so safe; Crop Native 4128x3096 is 1.54x the pixels and may overrun buffers sized for 4K), the MP4 header
size source, and the encoder's level / macroblock check.
nat1 (resizer only, size index 3 -> patched 640x480 case = 2304x1728): P1080355 (24p, 996 frames) and P1080356 (30p,
1425 frames) recorded without a crash, but the files stay 3328x2496: the clean 2304x1728 picture sits top-left (row
stride right) and the rest is stale buffer. The encoder takes its size from 0x24d982 (predicates on the movie mode;
3328x2496 branch movw at 0x24d9a4 / 0x24d9aa). nat2 patches those to 2304x1728 too. User also saw a mains-light wobble
at the end of the 30p clip when the hand left the frame.
nat2 (resizer + encoder size 0x24d982 both 2304x1728): the red recording border shows but recording never starts (no
red dot) and cannot be stopped; battery pull. So a third consumer still expects 3328x2496. Suspect: the buffer row
stride (nat1 showed the resizer writing 2304-wide rows at the 3328 stride) or the MP4 / SPS setup for key 0x96.
0x24d982 has no direct BL or pointer callers in program / postboot images (reached indirectly). Native test code stays
in opengate.c behind OG_NATIVE_TEST (0).
nat3 (encoder size 2304x1728 only, resizer stays 3328x2496): same hang, no red dot, live view runs, stop impossible.
So the stride / resizer is not the cause: the encoder (or its setup) itself will not start at 2304x1728. Likely it only
runs the sizes it has setups for (per-size tables keyed by the size class 0x24d946: 1 = 4:3, 640x480 / 3328x2496).
Card back on the safe build. Native blocked pending deeper encoder research.
enc1 (hook on 0x24d982, stock answers): no calls in standby; at record start 2 calls, key 0x96, return addresses
0xd2f086 and 0xd43af2, both in postboot2 (loaded at 0xd20000). 0xd2f082: encoder setup (stores w / h as u16 in a big
setup block after the per-mode record 0xd2eda8). 0xd43aee (via veneer 0xed2e78): recording setup, w / h at +0x2c /
+0x2e of r4+0x174. enc2 bisects: 24p gives 2304x1728 to the encoder setup only, 30p to the recording setup only.
enc2 result: 24p (encoder setup 2304x1728) hangs (P1080361/363 .mdt); 30p (recording setup only) records a normal
3328x2496 clip (P1080362). Cause found: postboot2 0xd4f370 whitelists the encoder size (1920x1080, 1280x720, 3840 /
4096x2160, 3328x2496, 3504x2336, 2880x2880) and turns any other size into 640x480 (+0x2c / +0x30), plus a secondary
size (1440x1080 for 3328x2496) and a class (6). A second list at 0xd5adf0 gives a size code. nat4: resizer + encoder
size 2304x1728 and both lists' 3328 / 2496 compares changed to 2304 / 1728 (cmp.w #0x900 / #0x6c0).
nat4 result: still hangs (P1080364 .mdt). The whitelist is at most part of it. postboot5's 3328 / 2496 constants are
network code ("recordScheduleID", "dlna:PN"), not related. enc3 (diagnostic): 24p gives the encoder setup 1920x1080
(a stock size, wrong for the mode): records -> the encoder checks a value list; hangs -> the setup must agree with
per-mode state. 30p = nat4 via the hook, tag photographed during the hang.
enc3 result: 24p (encoder setup 1920x1080) gets further: the recording dot flashes, but nothing is written
(P1080365 .mdt, 0 B) and stop hangs. 30p (2304x1728 everywhere, whitelists patched): no dot, hang (P1080366 .mdt).
Reading: a known size passes more checks than 2304x1728 (so more size lists exist past the two patched), and even a
known size hangs when it disagrees with the mode (buffers / recording setup sized for 3328x2496). Card back on safe4.
mk1 (14 call-site markers on the record-start path, tag shows first-hit order): 25p (stock size, records), 24p (encoder
setup 1920x1080, hangs) and 30p (2304x1728, hangs) all show the same order "b c 0 3 a 4 5" and 2 size calls:
recording setup (b), encoder setup entry (c), per-mode record (0), 0xd31ff6 (3), size code 0xd5add4 (a), 0xd32a4e (4),
hand-off blx 0xdd9c84 (5, ARM). Markers 6-9 (callers of the whitelist 0xd4f2fe) never fire: that list is not on the
movie path, so nat4's whitelist patch was moot. Conclusion: the setup path completes identically; the hang is after
the hand-off, inside the ARM encoder engine (0xdd9c84 onwards), which has its own size handling or buffers. A known
size (1920x1080) gets further there (recording dot) than 2304x1728.
**Native parked (19 Dec, user decision).** Full Sensor records 3328x2496 (upscaled). Resume point: the ARM encoder
engine after the hand-off 0xd2f48e -> 0xdd9c84 (postboot2); test code in opengate.c behind OG_NATIVE_TEST (1 nat,
2 encoder only, 3 caller log, 4 enc3, 5 mk1 markers), all off.

**Native resumed (31 Dec 2026, owner decision; desk study + probe build, NOT camera-tested).** Tags: [disasm] read in
the image, [emu] function run in an emulator on the image / live dump, [dump] live RAM dump `g80_live_1d00000.bin`,
[camera] earlier camera test, [inferred].

What the encoder engine does with the size:

1. `0xdd9c84` (ARM) does not encode or check anything. It copies the 0x2f8-byte set-up block into a message
   (`0xdea2a0`, type 1), hands it to `0xddcae8` (builds a 0x2d8-byte job object under a lock) and returns. The work
   runs later in the engine's own task. A refused start therefore never comes back to the caller: red border, no dot,
   no stop. That is the "hang" of nat2 - nat4. [disasm; the missing error path to the UI is inferred]
2. **Rate controller size list.** The H.264 encoder filter's connect step `0xeb7808` calls the rate controller's start
   `0xdbae7c` with width / height (object +0xc / +0x10). It calls `0xdb96b4`, a fixed list of sizes that returns the
   picture byte budget (w x h x 3/4, or x 3/8 when the config at +0x570 has +0x10 == 4): 4096x2160, 3840x2160,
   3504x2336, 3328x2496, 2880x2880, 1920x1080, 1440x1080, 1280x720, 960x540, 848x480, 720x576, 720x480, 640x480,
   640x360, 320x176. Any other size returns 0 and `0xdbae7c` returns error `0xab010002`. [disasm] Run in the emulator:
   2304x1728 -> 0 (stock); with the two compares of the 3328x2496 entry changed -> 0x5f1000. [emu] This fits the
   camera results: 1920x1080 is in the list (enc3: the recording dot came), 2304x1728 is not (no dot). [camera]
   It is the only place in the ARM engine that compares with 3328 / 2496 (scan of every `cmp` / `mov` / `movw`
   immediate in postboot2, ARM and Thumb, and of width / height pairs stored as data: none). [disasm]
3. **Stripe records in the encoder entry.** The engine cuts a 4K-class picture into two stripes. Their geometry is not
   computed: it is in the movie mode's encoder entry (`0x1d89cfc` + 0x68 x entry; +0x44 stripe count, +0x48 / +0x4c =
   {MB rows, first MB} of stripe 1, +0x50 / +0x54 of stripe 2), copied into the slot at record start (`0xd2eda8` ->
   `0x1f4b84`, a fresh copy on every call) and from there into the engine's descriptor (`0xf663fc`, `0xf92800`).
   3328x2496 entries hold {78, 0} {78, 16224}; 3840x2160 {68, 0} {67, 16320}; 3504x2336 {73, 0} {73, 15987};
   2880x2880 {90, 0} {90, 16200}; 720p 2-stripe {23, 0} {22, 1840}. [dump + disasm] With a 2304x1728 picture (144x108
   MB = 15552) the stock record starts stripe 2 at MB 16224, past the end of the picture. 2304x1728 needs {54, 0}
   {54, 7776}. That the stock records hang the hardware is inferred; that they are wrong is arithmetic.
4. **Nothing else is keyed by the size.** All 13 per-mode records the engine pulls for a mode (`0xf793b4`..`0xf79484`
   -> program `0x1f4b26`..`0x1f4ff0`: rate control, quantiser matrices, GOP, frame caps, the entry) were read for modes
   0x1b (3840x2160 30p), 0x1d (3504x2336 30p), 0x1f (3328x2496 30p) and 0x21 (2880x2880): byte-identical except the
   stripe records (and the 1:1 mode's frame caps). [emu + dump] The key record carries a size enum only (6 = 4:3);
   `0x24d982` turns it into width / height (the 3328x2496 `movw` pair nat2 patched). The size class `0x24d946` works
   on the enum, not on the numbers. [disasm]
5. Outside the encoder three more places compare with 3328x2496 and fall to a default for another size: `0xecd6a0`
   (aspect pair 320:240, default 416:240 = 16:9; thumbnail / display), `0xd5add4` (size code 0xc "4K class", default 5;
   nat4 patched it) and `0xecea1c` (code 6, default 4; both run the same branch in `0x2efbac`). The whitelist
   `0xd4f370` is not on the movie path (mk1). [disasm] None of them can stop a recording as far as read.
6. H.264: 144x108 MB needs no cropping; level 5.1 (entry +0x28 = 0x33) stays valid (15552 MB a frame against the
   level's 36864). [standard]

Open (not read): the stride the encoder uses for its input buffer (nat1: the resizer wrote 2304-wide rows into a
buffer laid out for 3328; with the encoder also at 2304 the buffer layout may follow, or not), and whether the camera
plays a 2304x1728 clip (PC playback is what counts).

Probe (`NATIVE_PROBE`, default 0 = not compiled, the release payload is unchanged; build with
`XCF=-DNATIVE_PROBE=1`): opengate.c `P_NAT` / `nat_put`, NOVA.CFG key `nat`, a sum of:

| Bit | What | Words |
|---|---|---|
| 1 | resizer: YUV size index 3 -> the 640x480 case with 2304x1728 (nat1) | `0x18d864`, `0x18d8b8`, `0x18d8be` |
| 2 | encoder and recording set-up size: `0x24d982`, 3328x2496 branch -> 2304x1728 (nat2) | `0x24d9a4`, `0x24d9aa` |
| 4 | rate controller list: the 3328x2496 entry answers for 2304x1728 (budget stays the 3328x2496 one) | `0xdb974c`, `0xdb9758` |
| 8 | stripe records {54, 0} {54, 7776} in entries 13, 14, 21, 26 (4:3 30p, 25p, 24.00p, 23.976p) | entry +0x48, +0x50, +0x54 |
| 16 | the list entry's budget scaled: 0x2d9000 / 0x16c800 | `0xdb976c`..`0xdb9778` |
| 32 | the three compares of point 5 | `0xecd6d0`, `0xecd6f6`, `0xd5ae14`, `0xd5ae7c`, `0xecea36`, `0xecea80` |
| 64 | log of the encoder filter's error reports (`0xeb2674` -> `nat_hook`): count, first error and source line in the GATE tag | `0xeb2674` |

Bits 4, 8 and 16 are dropped without bit 2. The words go in only while a Full Sensor set is in (24p, 25p or 30p),
never while recording; each is compared with its expected value first ("N--" in the GATE tag = refused, nothing
written) and goes back when the set goes out. All code sites match the live postboot RAM dump. The GATE tag shows
`4:3 N0f` (the bits in place, hex) instead of `4:3 2.3K`; with bit 64: `N4f 2 0002:0a44` = 2 reports, the first
error 0x....0002 at source line 0xa44. To fit the payload limit the probe build leaves out the menu's sensor diagram
and the menu preview notes. Probe build 31 Dec: payload `_end` 0x90fdb4.

Test order (cold boot each, Full Sensor 2.3K, 4K 24p MP4, 45-60 s with motion, then PC: ffprobe / MediaInfo size):

1. `nat=15`: the full set. Pass = a 2304x1728 file, clean picture, normal length and bitrate.
2. `nat=15` hangs: `nat=79` (15 + log), photograph the GATE tag during the hang.
3. `nat=15` records with rate trouble (very large or very small frames, stops after seconds): `nat=31`.
4. `nat=15` records but the thumbnail / playback picture is stretched: `nat=47`.
5. Knowledge only: `nat=11` (no rate controller word; expected: no dot) and `nat=7` (no stripe records).
6. Fallback that already recorded (nat1): `nat=1` gives a 3328x2496 file with the unscaled 2304x1728 picture top
   left. `ffmpeg -i in.MP4 -c copy -bsf:v h264_metadata=crop_right=1024:crop_bottom=768 out.mp4` turns it into a
   2304x1728 file without re-encoding (the encoder still spends bits on the unused area).

A hang needs a battery pull; everything is RAM only. If `nat=15` records a skewed picture (rows shifted), the input
stride is the remaining item: read the buffer descriptor the encoder filter gets at `0xeb7808` (media type +0x3c /
+0x40 and its stride field). If it still hangs with no report in the log, hook the return of `0xdbae7c` (caller
`0xeb7a64`) and the engine job's result instead of `0xeb2674`.

**Release form (1 Jan 2027, default build, commits 2000f97 / 54ed27b / cf4427f).** Owner decisions: Image Area Full
Sensor 2.3K records the true 1:1 file only; the 3328x2496 upscaled file and the 2304x1728 probe size are removed; no
NOVA.CFG key. What is in `developer/src/opengate.c` now:

- `P_NAT` + `nat_put(form)`: the words of `nat 987` without its log hook (resizer case 2296x1722, encoder size
  2296x1722, rate controller entry answers for every size with the budget of 2304x1728, stripe records {54, 0}
  {54, 7776}). They go in before a Full Sensor set and out after it. A word that is not stock refuses the set
  (`og_apply` returns -1, `og_poll` tries again); nothing is written then. `P_FULL` points the YUV size index to the
  640x480 case itself.
- `natfix_tick` (natfix4, camera-proven in the order that toasted with natfix2: 25p played, fresh 30p recorded and
  played, 24p control) runs in every G80 build. `-DNATFIX_LOG=1` still gives the `A:\NF*.LOG` probe.
- Removed: `NATIVE_PROBE`, `NAT_PB`, `NAT_PB_OLD`, `NP_TASKS`, `NATIVE_PROBE_SLIM`, `OG_NATIVE_TEST`, the NOVA.CFG keys
  `nat`, `natpb`, `natplay`, the natpb file changes in `expo.c`. The probe code is in git up to 86baeb1.
- Firmware other than 1.6 (words differ): the playback hooks are not installed, and a marked Full Sensor clip then
  gets no fix: the camera shows "This motion image cannot be played" or freezes on it (as the marked 2304x1728 clips
  did on 31 Dec). The same holds for a camera without NOVA running that is given such a card. NOVA only runs on 1.6
  (1.61 bodies are updated to 1.6 by the installer), so this is a note for other cameras and for a card used without
  NOVA.
- Tag: `OPEN GATE 4:3 · FULL SENSOR 2.3K · 24p` / `4592x3444 2x2 READ > 2296x1722 · NATIVE`, compact `4:3 2.3K`.
- Sizes: default release payload `_end` 0x90e7b4 of 0x910000 (0x90dbb4 before). The linker limit of the G80 payload
  is 0x918000 (journal); 0x910000 is where the webcam's `Ring.locate` stops looking for `hdr_mem` (0x90dc00 in this
  build).

**16:9 Full Sensor (1 Jan 2027, owner: on the roadmap of this release; NOT camera-tested).** Open Gate 16:9 full width
with Image Area Full Sensor 2.3K. Three sets (24 / 25 / 30p) on the 4:3 Full Sensor chain: the same keys (0x96 /
0x95), LVM 36 with sensor mode 4, the same rows and movie records, the 4:3 picture path (capture index, raw size
picker) with the window 4592x2584. Second form of the Native words: height 1292 in the resizer case and the encoder
size, budgets 0x111600 / 0x222c00 (2304x1296), stripe records {41, 0} {40, 5904}. [inferred from the camera's own
3840x2160 entries, which hold {68, 0} {67, 16320} in the live dump: the first stripe takes the odd row] The playback
fix accepts 2296x1292 and gives the player 2304x1296. Armed by `k4_poll` as an open gate set with `og_asp` 3; the
oversampled 16:9 (3840x2160, 24 / 25p) stays for every other Image Area choice. Auto does not pick it.
Open points for the camera: whether the encoder takes 81 macroblock rows with the 41 / 40 split; the picture shape on
the LCD in standby and while recording (the movie aspect word and the LCD ratio word stay the camera's 16:9 by
default; NOVA.CFG `og169` bit 1 sets the aspect word as in the 4:3 sets, bit 2 the LCD ratio; to be removed once one
form is verified); whether the player places the second stripe right (40.5 rows is not whole, unlike 54).

**Playable mark (1 Jan 2027, `expo.c` `c24_fix_poll`, NOT camera-tested).** Owner: clips stayed unmarked when he
changed a setting or entered playback right after stopping. Found in the code: (1) a burst that found nothing to
mark counted as failed, and three of them (the check at start is one) switched the fixer off until the next start;
(2) a recording started within 2 s dropped the pending clip, and the next burst reached only two clips back; (3)
nothing ran outside the plain shooting screen. Changes, G80 only: only open failures and refused writes count as
failed; the first try of a burst also checks four clips further back; in a camera menu or playback the mark is
written once the same screen has been up for 4 s and the recording stopped 5 s ago or more, without a toast. A clip
the player has already listed as unplayable may need playback to be entered again.

**Native recording + playback: what we learned (for other devs, 1 Jan).** Summary of "Native playback 2" to "21",
"SOLVED" and "true 1:1" below; those sections hold the evidence.

Chain of causes, in the order the player meets them:

1. The recorder and player know a picture size by a code (`0xd5add4`). 2304x1728 and 2296x1722 have none (code 5).
2. The player's track record of such a clip gets format class 5 with no time values. Class 5 decodes as two fields:
   the decoder waits for a second field and the camera freezes.
3. With class 8 (frames) the decode filter's time check reports `0xab010003` (source lines 0x6ed and 0x2072) and the
   camera shows "This motion image cannot be played". The frame duration `this + 0x15c` came from rate 2997 (3003)
   while the pictures carry the file's own times (24p: 3750).
4. With the frame duration equal to the clip's picture step the clip plays.
5. True 1:1 (2296x1722) is a 2304x1728 macroblock frame with the SPS cropping 8 columns and 6 rows. The player must
   get the coded size 2304x1728, otherwise the second decoder core's half lands at row 861 instead of 864.

Hooks (firmware 1.6 words only; stock words checked first, in only while in playback, restored on leaving):

| Address | Role | Change for a Native clip |
|---|---|---|
| `0xf906b0` | player clip set-up | class 5 -> 8, + 0x12c 1, + 0x138 90000, + 0x13c 3003; size 2296x1722 -> 2304x1728 |
| `0xe7e180` | decode filter format set-up | scan -> frames; rate 2997 -> 9000000 / picture step; size 2296x1722 -> 2304x1728 |
| `0xe811f4` | decode filter time check | picture step = half the first picture's time, written to `this + 0x15c` |

Practical pitfalls:

- The G80 hides every clip copied from a PC. Test only with clips the camera recorded.
- NOVA's playable mark (PANA box +8 `91 07` -> `48 00`) is written 2 s or more after the recording stops, while the
  camera stays on the recording screen. Up to 86baeb1, leaving that screen earlier left the clip unmarked, and it
  showed the toast (see "Playable mark" above for the change). Wait 10 s before a test.
- Reading codec registers from NOVA crashed playback for every clip (natplay 16). Log only memory the firmware hands
  to a hook.
- A NOVA.CFG value outside a key's range falls back to the key's default without a message. Check the range in
  `feat.c` before a round.
- The camera closes and reopens its decoders several times even for a clip that plays. Log a playable control clip
  in the same power-on and compare.
- A log write right at playback start can collide with opening the clip. The first write waits 4 s to 5 s.
- Moire on fine lines in Full Sensor clips comes from the sensor's 2x2 binning without an optical low-pass filter. The
  encoder and the 1:1 recording do not add it.

**Native playback, 31 Dec (camera finding + desk study; cause NOT found).** The camera's own playback freezes (battery
pull) as soon as it shows a 2304x1728 clip (P1090512 / P1090513); 3328x2496 and 3504x2336 open gate clips play. [camera]

Read in the files (out/clips_20261231, P1090510 3328x2496 against P1090512 / P1090513 2304x1728): [file]

- SPS / PPS are the same apart from the size (High, level 5.1, 2 reference frames, no cropping, no bitstream
  restriction); 8 slices a picture in both (4 a stripe; 2016 MB a slice against 4160).
- The PANA box is consistent: size after the rate byte `09 00 06 c0`, a 320x240 JPEG thumbnail, and the stripe record
  the player reads at box offset 0xa989 (`03 01`, length 0x1c: 2 stripes, {54, 0, 4} {54, 7776, 4}; 3328x2496 has
  {78, 0, 4} {78, 16224, 4}). So the player is told the right stripes: the stripe table is not the cause.

Read in the firmware: [disasm]

- The size lists with 3328 / 2496 outside the encoder are not the player: `0xecd6a0`, `0xecea1c` and `0xd4f2fe` (its
  four callers `0xecb396`, `0xecbff0`, `0xecf172`, `0xecf9de`) belong to the recording application (state `0x3e201ac`,
  movie mode ids at record +0x54, calls `0xd2ed02` / `0xd2eaee`); `0xd5add4` fills a content-list record (file info
  +0xf0 kind, +0x1a0 / +0x1a2 size -> class code); `0xd56392` picks the 160x120 / 160x90 / 160x106 / 120x120 small
  thumbnail and has no 3328 entry either (4:3 is its default).
- No other compare, `movw` or data pair with 3328 / 2496 / 208x156 exists in program or postboot2 (ARM and Thumb), and
  none of the H.264 level limits (MaxDpbMbs, MaxFS) is stored as a table. The player therefore does not keep a list of
  sizes: it takes a general path that works for 3328x2496 and fails for 2304x1728. The entry is
  `StcCodecControllerDecMov::open` `0xf5b390` (C++, virtual calls); the failing step below it was not reached.
- The encoder entry table `0x1d89cfc` (stripe records) is read only on the record path (`0x1f4b84` and its callers).

Open explanations, none proven: [inferred]

1. Decoded picture buffer count. Level 5.1 with 15,552 MB a frame allows 11 frames (184,320 / 15,552) where the
   camera's own 4K sizes give 5. A decoder that sizes its frame store from level and picture size overruns a store laid
   out for 5 frames. Test: the same clip with level 4.2 or 5.0 written in avcC and SPS (2 bytes).
2. A class decision by a threshold (4K path against FHD path) that puts 2304x1728 on the wrong side: buffers or the
   reducer for the monitor laid out for the other class.
3. The player trusts the PANA size for buffers and the stream for decoding, or the reverse.

No RAM patch is proposed: no patch site is known. A patch for playback would go in NOVA's slow loop (feat.c, where
`va_tick` / `fc_poll` run; it also runs in playback) under `p_playback()` (fw.c, memory mode `0x03c5b1f4` != 0x18), as
View Assist in playback does; the Native words of `nat_put` are in only while a Full Sensor set is applied.

Probe `NAT_PB` (expo.c, default 0 = not compiled, release payload byte-identical; build with `-DNAT_PB=1` next to
`-DNATIVE_PROBE=1`): the post-record marker reads the size after the rate byte and does not mark a clip whose size is
not 3840x2160, 4096x2160, 3504x2336, 3328x2496 or 2880x2880. Such a clip keeps `91 07` + its 'FA' / 'FB' tag, as open
gate clips had before the mark existed (computer only). A clip of such a size that already carries the mark (one of
the last-shot candidates, at the start check) gets `91 07` + `02 'FA' 00` back. NOT camera-tested: that the player
refuses an unmarked 2304x1728 clip without decoding it is inferred from the open gate clips before 19 Dec.

Test clips made on the PC from P1090513 (out/natpb/clips, 45 MB each, ffprobe reads all four): P1090601 unmarked
(`91 07`, 'FA'); P1090602 level 4.2; P1090603 level 5.0; P1090604 PANA size 3328x2496. NOVA does not touch them (not
last-shot candidates). One file on the card at a time, in DCIM/109_PANA; a freeze needs a battery pull, then the file
is deleted on the PC. 601 passes = the unmarked fallback is safe. 602 or 603 plays = explanation 1, and the fix is a
level byte in the post-record marker (or in the encoder's SPS set-up). 604 plays = explanation 3.

Camera result 31 Dec: the player hides every clip copied from a PC, also a copy of a normal 4K clip (P1090514 copied
as P1090660: hidden; the camera's own clips visible). The four PC clips therefore show nothing. [camera] `NAT_PB` now
has a NOVA.CFG key `natpb` so that the test runs on clips the camera recorded (expo.c `fix_one`, fresh clips of an
unknown size only; default 1; NOT camera-tested):

| natpb | The fresh 2304x1728 clip | Meaning of the result |
|---|---|---|
| 0 | marked as any open gate clip | reference: the freeze |
| 1 | not marked | no freeze = the fallback is safe (the clip may be hidden) |
| 2 | marked, level 5.1 -> 4.2 in avcC and its SPS (`nat_pb_level`, 2 bytes) | plays = explanation 1 (frame store) |
| 3 | marked, level 5.1 -> 5.0 | plays where 2 does not = the player refuses a level below the size's minimum |
| 4 | marked, PANA size rewritten to 3328x2496 | plays = explanation 3 |
| 5 | marked, PANA size + video track header (tkhd) + sample entry (stsd avc1) rewritten to 3328x2496; SPS stays | plays = the freeze follows a container size |
| 6 | marked, tkhd + avc1 rewritten, PANA left at 2304x1728 | with 5: which container field |
| 7 | marked, maker-note size code (PANA +0x457c, tag 0x9d) 5 -> 0x0c | the size class stored in the file ("Native playback 3") |
| 8 | marked, SPS with bitstream restriction (picture buffer 5 frames), 24p only | the picture buffer size from the level ("Native playback 5") |

**Native playback 2, 31 Dec later (camera results + second desk study; cause still NOT found).** Camera, clips the
camera recorded: natpb 1 (not marked) hidden, no freeze; natpb 2, 3 and 4 freeze. So the level is not the cause
(explanation 1 out) and the PANA size alone is not. A marked 2304x1728 clip is absent from the thumbnail grid (not even
as a broken entry) while the grid works; opened in single view as the newest file it freezes as soon as the still would
show, without Play. [camera] In natpb 4 the track header and the sample entry still said 2304x1728. [file]

Read below `StcCodecControllerDecMov::open` (all ARM, postboot2): [disasm]

- `0xf5b390` -> `0xf5a990` -> codec interface (factory `0xf772b0`, classes with vtables `0x1051cf8` / `0x1051e18` /
  `0x1051d88`), open `0xf91294`. It builds a 0x230-byte set-up (`0xf906b0`) and posts it (`0xf2e2cc` -> `0xe99a6c`,
  command `0xde197c`) to the decode mode object (`0xdea8b8` factory, `0xdff7ec`, open `0xdff310`).
- The video part `0xf90248` takes from the clip's stream record: width / height (+0x11c / +0x11e), frame rate (+0x128),
  the stripe count (+0x13e) and the stripe records (+0x140, 6 bytes each: MB rows, first MB, slices). These are the
  numbers of the PANA stripe table, so the player hands the clip's own stripes on; none is computed from a size list.
- "Larger than FHD" is `0xe68c68`: width x height > 0x1fa400 (1920x1080). 2304x1728 is on the 4K side, like 3328x2496.
  With it and two stripes the set-up gets the two extra frame memories (`0xf8ff54`, memory ids 0x71 / 0x72) and the
  stripe records.
- The decoder limits come from `0xd32cee` (Thumb): class 1 = 1920x1088, 28 Mbit/s; class 2 = 4096x2160, 100 or
  200 Mbit/s. No per-size entry. `0xf8f260` returns 3 only for 50p / 60p with width 3840 or height 2160 (two decoders,
  not a G80 mode).
- The stripe records reach the decode plug-in as property 0x0a000101 (`0xe2772c` / `0xe278fc` -> handler `0xe08f90`).
  The frame store of the decode filter (connect `0xe816cc`) is computed: stride = width + 93 rounded to 128-pixel
  steps, (height + 30) x 1.5 rows. 2304x1728 -> 2432 x 1758. General.
- Only one H.264 SPS parser exists on the ARM (`0x664516`, Thumb): the slices are parsed by the codec hardware / APU,
  not by ARM code that could be read here.

So down to the plug-in level nothing is keyed by 3328x2496 and nothing rejects 2304x1728. What is left: [inferred]

1. The application above the player (content list, thumbnail grid, single view) classifies by size. The three lists of
   nat bit 32 are the only ones (`0xd5add4`: 3328x2496 = code 0xc, any unknown size = code 5, the code of 320x240).
   The grid leaving the clip out is such a decision. The earlier note "recording application only" for `0xecd6a0` /
   `0xecea1c` came from their callers; `0xd5add4` fills a content record. Test: natplay 1 / 7.
2. A container size the application or the demuxer trusts (tkhd / stsd) against the stream. Test: natpb 5 / 6.
3. The codec hardware itself (stripe height, reduced output 1152x864 for the monitor path): not readable from the ARM
   image. The log (natplay 8 + 16) shows whether an error is reported before the freeze and whether NOVA's task
   survives it.

Probe `natplay` (opengate.c, `NAT_PB`; NOVA.CFG key, default 0; NOT camera-tested), a sum of:

| Bit | What | Words |
|---|---|---|
| 1 | size code `0xd5add4`: 2304x1728 answers as 3328x2496 | `0xd5ae14`, `0xd5ae7c` |
| 2 | aspect pair `0xecd6a0` the same | `0xecd6d0`, `0xecd6f6` |
| 4 | size code `0xecea1c` the same | `0xecea36`, `0xecea80` |
| 8 | log: decode filter error reports `0xe7b13c` (error, source line) and failed open of the decode mode `0xdfd9dc` (command, error); count + first four | `0xe7b13c`, `0xdfd9dc` |
| 16 | the log is written to `A:\NATPLAY.LOG`: at the start of playback, every second for 12 s and at each new report | none |

The words go in while the camera is not in recording live view (`p_playback`) and go back in recording live view; each
is compared with its stock value first (refused = nothing written, the log shows `ee`). While bits 1 / 2 / 4 are in, a
real 3328x2496 clip is the unknown size. A log line: `NP <seq> <ms> <words in, bit mask> <reports> <a>:<b> ...` (hex;
b with bit 31 set = from `0xdfd9dc`). After a freeze and a battery pull the last line tells how long NOVA's task ran.
Bit 16 writes to the card in playback (not done anywhere else in NOVA): use it only with a test card.

NOVA.CFG probe keys back at their defaults (nat 0, natpb 1, osfhd 0) while other keys kept their values, two ways:
(a) a start with a payload built without the probe flags: the serialiser writes only the keys it knows, so the next
automatic save drops `nat` / `natpb` / `osfhd` / `natplay`; (b) a NOVA.NEW left on the card: it is read before NOVA.CFG
(30 Dec rule), so a NOVA.CFG edited on the PC loses against the older NOVA.NEW. Also a value above a key's range reads
as the default (natpb 5 / 6 on an older probe build = 1). When editing on the PC: delete NOVA.NEW, and run only the
probe payload on that card.

**Native playback 3, 31 Dec night (camera rounds A / B + file compare; leading cause found in the file, NOT
camera-tested).** Round A, natpb 5 (PANA, tkhd and avc1 all 3328x2496, checked in the file): freeze. So explanation 2
(container size) is out. Round B, natpb 0 + natplay 25: freeze; `A:\NATPLAY.LOG` held one line,
`NP 06 00008e76 c3 0000`. [camera] Reading: the file was overwritten at each write, so this is the seventh write
(seq 0 - 6), 36.5 s after start; words 0, 1 (size code) and both hooks were in; no report came through `0xe7b13c` or
`0xdfd9dc`. NOVA's task lived about 6 s into playback although the picture froze at once, so the freeze is not an
immediate stop of the whole system. The stop after seq 6 can be NOVA waiting inside the file write (file system held by
the hung player) as well as a later system stop: this log cannot tell them apart. [inferred] No NOVA.NEW was on the
card, so cfg-reset cause (b) is out for that case; (a) and the range rule stay.

File compare of all clips of 31 Dec (`developer/out/clips_20261231/`): [file] the PANA box holds the clip's Panasonic
maker note; at PANA box +0x457c (4K-class layout) stands the entry `9d 00 01 00 03 00 01 00 00 00 XX 00` (tag 0x009d,
SHORT, count 1). XX = 0x0c in every 3840x2160, 3504x2336 and 3328x2496 clip (all play) and 5 in every 2304x1728 clip
(all hidden or freezing, 10 of 10). These are the codes of `0xd5add4` [disasm]: 0x0c = the 4K sizes, 0x0b = 1920x1080,
5 = 320x240 and every size the function does not know. So the recorder stores the size class in the file, and a
2304x1728 clip says "320x240 class" for a 4K-class stream. natplay bit 1 could not help: it changed the answer of
`0xd5add4` in playback, while the code had been written at record time; every recording so far used nat 15, never
bit 32. That the player reads this entry and sets up the small class from it is [inferred], not read in the disassembly.
The other bytes that differ between a 2304x1728 and a 3328x2496 PANA box also differ between two clips that play.

Tests for it, both keep the 2304x1728 picture:

- record with `nat 47` (15 + bit 32): `0xd5add4` answers 0x0c for 2304x1728 while recording, so the camera writes
  0x0c itself. No new build needed. Tag `N2f`.
- `natpb 7` (expo.c): marked, and the entry is rewritten 5 -> 0x0c after the recording (only when the 12 bytes at
  PANA +0x457c are exactly the entry with value 5).

`natplay` bit 16 now keeps every line (the whole text is rewritten at each write, 640 bytes, the last line is replaced
when full); the counters move before the write, so a write that never returns is not repeated.

**Native playback 4, 31 Dec night (camera rounds on build 615b67bc; cause still NOT found).** `nat 47` + natpb 0: the
clip carries 0x0c in tag 0x9d and is marked, and it freezes. So the size class in the file is not the cause. [camera]
`nat 47` + natplay 24, 20 s wait: 12 log lines about 1.1 s apart, hooks in, no report. NOVA's task runs through the
whole freeze and neither `0xe7b13c` nor `0xdfd9dc` is called: a firmware task waits for something that never comes;
the system as a whole does not stop. [camera] Out so far: level, PANA size, tkhd / avc1 sizes, the three size lists in
playback, the size code at record time.

Probe for "which task waits, and where": `natplay` bit 32 (opengate.c `np_tasks`, NOT camera-tested). The tasks are
ThreadX threads under a uITRON layer, one 0x144-byte block each from `0x1d204b4` (218 in the 21 Dec RAM dump): +4 run
count, +8 saved stack pointer, +0x30 ThreadX state, +0xd8 entry, +0xec uITRON state (2 ready, 4 waiting, 0x10
dormant), +0x100 wait factor (1 sleep, 2 delay, 4 semaphore, 8 event flag, 0x10 / 0x20 data queue, 0x40 mailbox,
0x80 mutex), +0x104 object id, +0x108 object block. [dump] In recording live view NOVA notes every run count once a
second; 5 s and 11 s after playback starts it writes every task that ran since and is not dormant:

`<id> <ThreadX state> <uITRON state> <wait factor> <object id> <object> <run count> <entry> : <up to 8 code addresses from its saved stack, top first>`

to `A:\NT<entry><snapshot><part>.LOG` (entry A = first time in playback since power-on, B = second; snapshot 1 / 2;
parts of up to 6 KB). One power-on gives both sides of the compare: playback on a clip that plays (A), then on the
2304x1728 clip (B). A task that is in B with a wait and call chain it does not have in A, with the same run count in
B1 and B2, is the stuck one; its code addresses name the function. The stack layout of a saved task was not checked
on a camera (the dump's stacks are empty), so the chain is a scan of the first 192 stack words for values inside the
firmware's code range and can hold a stray data word.

**Native playback 5, 31 Dec night (task snapshot read; leading cause = picture buffer size from the level, NOT
camera-tested).** Round on build ddb4cc0f, `developer/out/clips_20261231/nt_round1/` (A = a 3840x2160 clip, B = the
2304x1728 clip, frozen). [camera] Read of B against A, addresses from the saved stacks: [disasm]

- Task 0xd3 (application): inside a synchronous request `0x3141c0` (message to destination 1, waits for the reply on
  data queue 0x20), from `0x222b2d` / `0x2da6fc`. Same run count in B1 and B2: it waits.
- Task 0x13: in `0x996eb2` -> `0x996c5a` -> `0xd37c24` (postboot1 / postboot2, Thumb): sends message `0x2000000b` to
  destination 4 (dispatcher task 0x12 `0xa0321` -> `0xed00fc` -> `0xd3d0a6`) and waits for the reply on data queue
  0x24. Same run count in B1 and B2: it waits for the picture.
- Task 0x14 (`0xd3cfd3`, the receiver of that message): back in its message loop, still running. It started the
  work and waits for a completion that is reported later.
- Tasks 0x8a - 0x8f (entry `0xef5acc`, thread wrapper `0xf13f84`): six filter threads of the codec pipeline, all in
  their message loop `0xeb13ec` waiting for the next message (`0xf2670c`), run counts 0x23ca .. 0x22f2e and the same
  in B1 and B2. Not in A at all (pipeline already closed there). So the pipeline was built, ran tens of thousands of
  times within 5 s, then every thread went idle with nothing delivered and nothing reported.

So the player is not refused: it starts decoding and the decoder never hands out a first picture. What differs in the
stream for that: [file] the SPS (only in avcC, none in mdat) says level 5.1 and has no bitstream restriction, so a
decoder takes its picture buffer size from the level: 184320 / (width x height in macroblocks). That is 5 frames for
3840x2160, 3328x2496, 3504x2336 and 2880x2880, 4 for 1920x1080 at level 4.0, and 11 for 2304x1728 (144 x 108). A
decoder that puts out the first picture when its buffer is full, or allocates the buffer from this number, behaves
differently only for our size. That the camera's decoder does this is [inferred]. The level tests of 31 Dec did not
cover it: level 5.0 gives 7 frames, and level 4.2 allows only 8704 macroblocks a frame (ours 15552), so both left the
stream outside what the camera ever plays.

Test `natpb 8` (expo.c `nat_pb_sps`): marked, and the SPS replaced by one of the same length (49 bytes) with a
bitstream restriction, num_reorder_frames 2 and max_dec_frame_buffering 5; the room comes from coarser HRD scales (bit
rate and buffer size the same to 0.01 %). Written only when the SPS is byte for byte the known 2304x1728 24p one. The
picture stays 2304x1728 and no coded data changes. The same change made on the PC:
`developer/out/clips_20261231/pc_sps/P1090659_nat47_sps5.MP4` (ffmpeg decodes it without a message; the stream is
I B B P, so 2 reorder frames is right).

**Native playback 6, 31 Dec night (natpb 8 result + next probe; cause still NOT found).** `nat 47` + natpb 8: the
fresh clip carries the bitstream restriction (reorder 2, buffer 5, checked in the file) and is marked, and it freezes.
[camera] So the picture buffer size from the level is not the cause, unless the decoder does not read the VUI.
`nat 47` + natpb 1 (owner's round, build ff48cbcf): not marked (`91 07`), tag 0x9d = 0x0c from nat bit 32: the clips
are listed and the camera says the media cannot be played, no freeze. With code 5 (nat 15) the same clips were hidden.
[camera] So the size code in tag 0x9d decides the listing, the `91` header makes the player refuse before decoding,
and only the marked clip goes into the decoder and stalls. Fallback if no fix is found: nat bit 32 + not marked =
visible and refused cleanly. In the thumbnail grid such a clip has a placeholder picture and stands with the other
unplayable files, not in number order: the listing treats it as an unsupported file. [camera]

Owner's candidate "the playback resizer has a size-index table like the recording one": the recording function
`0x18d838` (nat bit 1) takes an index the recording mode sets (`[r0 + 0x2bc]`, 8 cases) and is called only from the
recording set-up `0x18d8de`; it is not a look-up by picture size and playback does not come through it, so its words
in playback would change nothing. [disasm] A size-keyed step on the display side of playback is not found yet; the
next probe is made to find where the flow stops instead of guessing the place.

Probe `natplay` bit 64 (opengate.c `np_vhook`, NOT camera-tested): call counts of the decode filter's 64 virtual
methods (vtable `0x10307b8`, slots 0 - 63). In playback each slot points to an 8-byte stub in NOVA that counts and
goes on to the method; the slots get their values back in recording live view. Installed only when slot 0 and the
connect slot (5) hold the 1.6 values. Written at the task snapshot moments (5 s, 11 s) to `A:\NC<entry><snapshot>.LOG`,
eight lines of eight counts (hex), slot 0 first. A method that is called in entry A (a clip that plays) and never in
entry B names the step the 2304x1728 clip does not reach (input, decode start, picture out, end of stream). For room
this build is made with `-DNAT_PB_OLD=0`: natpb 2 - 6 (answered on the camera) are left out and act as natpb 0.

Round on build 73718b43 (natplay 120): every `NC*.LOG` is zero. Cause: the table address in that build was 8 bytes
too high (the vtable pointer `0x10307b8` is slot 0 itself), so the install check refused and no slot was changed;
bit 64 did nothing in that round. [file] The task logs of that power-on (`nt_round2`): entries C, D, E show no codec
pipeline threads and task 0x13 idle in its loop, entry F (the 2304x1728 clip) shows the six threads and task 0x13
waiting as before. So the 3328x2496 Crop clip did not hang the player in that round; why the camera did not play it
is open (its file was not kept; header mark and tag 0x9d to be checked on the next one). Fixed in the next build.
Still untested in playback on a marked 2304x1728 clip: natplay bits 2 and 4 (`0xecd6a0`, `0xecea1c`; round B had bit
1 only). `0xecea1c` gives class 6 for the 4K sizes and class 4 for an unknown size and sits in the module task 0x13
waits in, so natplay 7 is a round of its own.

Same round, owner: the two marked 3328x2496 Crop clips (header `48`, tag 0x9d = 0x0c) were "not playable" without a
freeze under natplay 120 and play again with natplay 0. [camera] Bit 64 changed nothing in that build, so one of bits
8 / 16 / 32 does it. Suspect, not proven: bit 16 wrote `NATPLAY.LOG` the moment playback started, while the player
opens the clip. From the next build the first log write comes 4 s after playback starts (the task and count files
already come at 5 s and 11 s). Which bit it was is settled by the next round with a clip that plays.

**Native playback 7, 31 Dec night (method counts read; cause still NOT found).** natplay 7 (all three size lists in
playback) on a marked 2304x1728 clip: freeze. [camera] So the size lists are out for playback too.
Round on build 5e032280, natplay 96 (`developer/out/clips_20261231/nt_round3/`): entry A = the 3328x2496 Crop clip,
shown and played; entry B = the 2304x1728 clip, frozen, B1 = B2. [camera] Counts of the decode filter's methods
(slot: A after 5 s, four still / play cycles | B): [file] + [disasm]

- construct / connect / start (slots 3, 4, 12: 4 | 1; 5 connect `0xe816cc`: 8 | 2; 43 start `0xe7e838`: 4 | 1): the
  filter is built and started for the 2304x1728 clip like for the other.
- slot 8 `0xe7da50` (a pin has room / data, passed on to `0xeb1660`): 0x7b | 0x3c. Called 60 times for the
  2304x1728 clip, twice as often as for one cycle of the clip that plays: the input side keeps being served.
- slot 49 `0xe7f2cc` (the filter's handler of the decode plug-in's events: this, event id, record) and slot 32
  `0xeb1584` (posts that event to the filter's own queue): 0xb6 | 3. About 45 events for one still of the clip that
  plays, 3 in all for the 2304x1728 clip.
- stop `0xe7e960` (44), `0xe81c7c` (54), tear-down `0xe7ea20` (59), destructor (1): 4 | 0. Never reached.

So the decode plug-in takes the stream in and, after three events, never reports anything again: no picture, no
error, no end. Which three events come, and which one of the playing clip's sequence is the first that is missing,
is the next probe: with natplay bit 64 the first 12 calls of slot 49 are kept (event id, filter state, four words of
the record) and written to `A:\NE<entry><snapshot>.LOG`. For room `-DNAT_PB_OLD=0` now leaves natpb 2 - 8 out (all
answered on the camera); a build with them no longer fits under the limit.

**Native playback 8, 31 Dec night (event order read; cause still NOT found).** Round on build 775ff923
(`developer/out/clips_20261231/nt_round4/`), stills only. Events the decode filter gets (id): the 3328x2496 clip
2, 4, 3, **1**, 4, 4, 4, 3, 4, 4, 3, 4 ...; the 2304x1728 clip 2, 4, 3 and then nothing. [camera] Event `0x0b000001`
with an empty record comes from the plug-in's callback `0x100aab4` (type, ?, plug-in, record): the layer below (the
codec engine around `0xdd0e98` / `0xdd0f90` / `0xdd101c`) calls it with type 1 when a picture is decoded; the
callback matches the picture's record and sends event 1 (`0x100ae30`). Types 2 / 3 / 4 give events 2 / 3 / 4.
[disasm] So for the 2304x1728 clip the first picture is never reported as decoded. Open: is type 1 never called (the
codec engine / hardware never finishes the picture), or called and dropped by the callback's checks. Probe (natplay
bit 64, NOT camera-tested): the callback's first word goes to a counter in NOVA (`np_cbh`, verified `e92d41f0`,
restored in live view); calls by type and the first six type 1 records are added to `A:\NE*.LOG` (line `CB` = counts
of type other, 1, 2, 3, 4).

**Native playback 9, 31 Dec night (callback counts read; cause still NOT found).** Round on build 26a8c411
(`developer/out/clips_20261231/nt_round5/`): the Crop still shows with the callback hook in. Type 1 calls of
`0x100aab4` in 5 s: 0x55 for the Crop clip, 0x9e for the 2304x1728 clip, 0x14e after 11 s (still coming during the
freeze). The first six of each: object state +0x18 = 4, +0x18c = 0x10; record word 2 always 1 for the Crop clip and
1, 2, 1, 2 for the 2304x1728 clip. [camera] Reading: with state 4 the callback returns at its first compare
(`0x100aac4`), for both clips, so these six calls send no event for the Crop clip either. The object calls its own
slot 32, so it is a filter object of this family, but the vtable was not logged: these calls may belong to another
filter (audio) and `0x100aab4` may not be the sender of the video filter's event 1 at all (27 places hold the id).
"The plug-in drops the pictures" is therefore not shown yet. [inferred] Record word 2 is stored as the result at
+0x138 and compared with 2 at `0x100ab40`; its meaning is open.

Probe (natplay bit 64, NOT camera-tested), written to `A:\NE*.LOG` after the event lines:
- `CB` line as before, then up to 10 kinds of type 1 call: vtable of the object, state, record word 2, count, and from
  the first call of the kind record word 0, picture index +0x148, that picture's state and id (table +0x15c), +0x18c,
  +0x144;
- `P <event id> <return address> <count>`: who calls slot 32 (post an event) of the video decode filter, up to 8
  kinds. Names the code that sends `0x0b000001` for the clip that plays.
The task snapshot (bit 32) is left out of the build for room (`NP_TASKS 0`).

**Native playback 10, 31 Dec night (renderer identified; cause still NOT found).** Round on build 994c10ea
(`developer/out/clips_20261231/nt_round6/`): every type 1 call of `0x100aab4` belongs to an object with vtable
`0x1055228`. [camera] That class is the presentation filter after the decoder (its start `0x100b744` sets 90000 or
1000 ticks a second and registers `0x100aab4` with a display-side timer `0x101c468`; the calls below it go to
`0xd69034` / `0xd6a3b0` / `0xd6a280`): the video renderer, and type 1 is its display tick. [disasm] For the Crop clip
it goes 4 -> 0x40 -> 8 and in state 8 holds a picture (id 0x7713ba80, record state 4); for the 2304x1728 clip it stays
in 0x40 = waiting for the first picture. So the renderer is not the cause; it starves. Record word 2 (1, or 1 / 2 in
turn) is a property of the tick, meaning open. The decode filter's events are posted from `0xe7b4fc` (ids 2, 3, 1)
and `0xe7b488` (id 4), both inside its callback `0xe7b4a4` (record: type, id, argument, filter), which the decoder
core calls: the sender of `0x0b000001` is above that call. [camera] + [disasm]

Probe (natplay bit 64, NOT camera-tested): the first word of `0xe7b4a4` (`e92d4010`) goes to NOVA; per event id the
count, the caller, record words 0 / 2 / 4 and six code addresses from the caller's stack are kept and written to
`A:\NE*.LOG` as lines `C<id> <count> <lr> <w0> <w2> <w4> <six addresses>`. The hook on `0x100aab4` is gone.

**Native playback 11, 31 Dec night (sender of event 1 found: it starts as an interrupt; cause still NOT found).**
Round on build 5a3124ce (`developer/out/clips_20261231/nt_round7/`). The 2304x1728 clip of this round was not marked
(header `91 07`, tag `02 'FB'`, rate byte 0x21), so the camera refused it without decoding and entry B holds no
2304x1728 data. [camera] + [file] Why the marker did not write: not found. The build changed nothing in expo.c; the
finder reads this file's layout correctly on the PC (moov -> udta -> PANA at 0x1f9c, tag record in the first 512
bytes). The marker only runs after a recording that ended normally, once the camera has stayed 2 s on the plain
recording screen, in a burst of at most 6 tries 0.5 s apart; leaving that screen ends the attempt, and after 3 bursts
without success it stays off until the next power-on (`c24_fix_poll`). One of these is the likely reason; the sheet
now asks for 10 s on the recording screen before Playback, and for a header check when the clip is copied.

Entry A (Crop clip): `0x0b000001` reaches the filter's callback from `0xe482e0`, 0x2a times in 5 s. [camera] That is
`0xe482a8`, which builds the event and calls the callback stored in the decoder core (`[core + 0x70]`). The core
registers `0xe482a8` when it is set up (`0xe4a674` at `0xe4a790`, through `0xe337a8`), and it is called from
`0xe1e534` in the interrupt service task `0xe1e498` (task 0x6e): wait for event flags, flag -> source number (table
`0x102e648`), handler of that number (table `0x41f8ad4`). [disasm] Events 2 and 3 come another way (worker thread
`0xd62268` -> `0xe33784` -> `0xeba0ec` -> `0xef7098` / `0xef6fe4`). So event 1 starts as a hardware interrupt of the
decoder, and for the 2304x1728 clip that interrupt, or its flag, never comes. Probe (natplay bit 64, NOT
camera-tested): the compare at `0xe1e518` goes to a counter per source number 0 - 39 (`np_irqh`, verified
`e3530025`, restored in live view); lines `I` in `A:\NE*.LOG`, eight numbers a row.

**Native playback 12, 31 Dec night (interrupt sources read: the picture stage of the codec never reports; cause still
NOT found).** Round on build 5a3bd78b (`developer/out/clips_20261231/nt_round8/`), 2304x1728 clip marked this time
(10 s on the recording screen before Playback). [camera] + [file] Source counts after 5 s:

| Source | Clip that plays | 2304x1728 |
|---|---|---|
| 3 / 4 (core 0), 12 / 13 (core 1) | 0x18, 0x12 | 0 |
| 5 (core 0), 14 (core 1) | 4, 3 | 0 |
| 6 / 7 (core 0), 15 / 16 (core 1) | 0x26, 0x1e | 1 |
| 8 (core 0), 17 (core 1) | 4, 3 | 1 |
| 22 | 0x334 | 0x288 |

No source counts only for the 2304x1728 clip, so the hardware reports no error interrupt. [camera] Who owns the
sources (`0xe1df64` registers {source, handler, argument}; 60 callers): [disasm]

- Sources 3 / 5 / 6 / 8 (core 1: 12 / 14 / 15 / 17) are registered by one class, the codec unit: vtable `0x1030658`,
  23 methods, one object per core (`[this + 0x30]` = core; hardware at `0x7c060000` / `0x7c070000`). Methods 3 - 12
  drive the picture stage through the library in the program image (`0x1a83bc`, `0x1a84b6`, set-up `0x1a90d2` in
  method 6, start `0x1a9410` in method 10, `0x1a9304`, `0x1a950e` - `0x1a9566`) and own sources 3 / 5; methods 13 - 21
  drive the stream stage (`0x1a9c04` set-up in method 14, `0x1a9dcc` start in method 16, `0x1a9d62` - `0x1aa124`) and
  own sources 6 / 8. The counter sits before the check for a handler, so 4 / 7 / 13 / 16 count without one.
- The decoder core (base vtable `0x10305b8`, H.264 class `0x10306c8`, the other `0x1030708`) creates the unit
  (`0xe337a8`, constructor `0xefba28`) with `0xe482a8` as the handler of source 3: that is event `0x0b000001`.
- So for the 2304x1728 clip the stream stage ran once on each core (events 2 and 3 once) and the picture stage never
  reported: either it was never started, or it was started and the hardware never finished.

The file's stripe table is as it should be (PANA + 0xa990: 2 stripes, {54 rows, MB 0, 4 slices} {54, MB 7776, 4};
3328x2496 has {78, 0, 4} {78, 16224, 4}), and the stream holds 8 slices a picture at rows 0 / 14 / 28 / 42 / 54 / 68 /
82 / 96 (3328x2496: 0 / 20 / 40 / 60 / 78 / 98 / 118 / 138). [file]

Probe 12 (natplay bit 64, NOT camera-tested; the decode filter's counts, event list and callback / post hooks of
probes 5 - 11 are out): the slots 3 - 22 of the codec unit's vtable go to stubs in playback (slots 0 - 2 take stack
arguments and stay). Per slot: calls (counted on entry), first caller, last return value, first return value that is
not 0. Per core for methods 6 / 8 / 10 / 14 / 15 / 16: the first call's argument record (22 words). The order of the
first 128 returns. `A:\NC*.LOG`: `slot calls caller last-return first-error`; `A:\NE*.LOG`: `I` source counts, `S`
order (byte = slot + core x 0x20 + 0x80 when the return value is not 0), `A<slot><core>` argument records. Reading:
method 10 with 0 calls for the 2304x1728 clip = the picture stage is never started (the caller in entry A names who
starts it); method 10 called = started and not finished, and the argument records of entries A and B show what the
hardware was given.

**Native playback 13, 1 Jan (the 2304x1728 clip gets the two-field decoder class and height 1552; first fix
candidates, NOT camera-tested).** Round on build 41e148dc (`developer/out/clips_20261231/nt_round9/`; entry A = a
3840x2160 clip that plays, entry B = a marked 2304x1728 clip, freeze). [camera]

- Entry B calls only unit methods 3 / 13 (open), 14 / 19 / 15 / 20 (stream set-up and its first interrupt) and then
  nothing: never 22, 6, 4 / 7 / 8, 16 (stream start), 9 / 10 (picture). No method returns an error and none hangs
  (every call returned). Entry A goes on after 15 / 20 with 22 (returns 1, caller `0xe4a3e8`), 6 (`0xe49f44`), 4, 7,
  8, 16 and then 9 / 10 per picture.
- First caller of method 3: `0xefd0a4` in A, `0xefc5e8` in B. These are the open methods of the two decoder core
  classes (`0xe338c0` builds one by type): type 2 = vtable `0x1030708` (A), type 1 = vtable `0x10306c8` (B). Type 1
  handles two fields a picture (its picture set-up `0xefbaa8` halves the height, its event 3 handling `0xefc258`
  alternates a first / second field state); type 2 handles frames. [disasm]
- The decode filter picks the type in `0xe7e180` (this, input pin, media format): format + 0x2c = `0x100001` ->
  type 2, any other value -> type 1 (`0xe7e29c` - `0xe7e2a4`, `0xe7e310` / `0xe7e338`). `0xe7a968` turns the format
  into the record the core gets: width (+0x3c), height (+0x40), scan (`0x100002` -> 1, `0x100001` -> 2). [disasm]
- Stream set-up record (method 15) in B: width 0x900, height 0x610 (1552), scan 1. In A: 0xf00, 0x870, scan 2.
  [camera] So the upstream filter hands the decode filter a format that says 2304 x 1552, two fields. The file says
  2304 x 1728 everywhere (tkhd, avc1, PANA + 0x3c; SPS 144 x 108 macroblocks, frame_mbs_only 1, no cropping) and
  holds no 0x610. [file] Where 1552 and the scan come from is NOT found: no table in the firmware holds 0x900 with
  0x610, and every `0x100001` / `0x100002` immediate in the images is a compare.

So the freeze is the frame stream running through the two-field decoder: after the first stream interrupt that
class waits for a second field that never comes. [inferred]

Probe 13 + fix candidates (natplay now 0 - 511; NOT camera-tested):

| Bit | What |
|---|---|
| 64 | as probe 12 (argument records now only methods 14 / 15, 12 words; order of the first 64 returns), plus: the first word of `0xe7e180` goes to a hook that keeps the first two formats (caller, four code addresses from its stack, 24 words, address), lines `F<fixed count>` in `A:\NE*.LOG` |
| 128 (needs 64) | fix candidate: in that hook a format with width 2304, height 1552 or 1728 and a scan that is not `0x100001` gets scan `0x100001` and height 1728 before `0xe7e180` runs; nothing else is touched, so other clips play as stock |
| 256 (needs 64) | diagnostic: `0xe7e2a4` `movne r7, #1` -> `mov r7, #0`, the decode filter always builds the frame class; the format stays as it came (a picture with the wrong height is possible) |

All words are compared with their stock values before the write and go back in recording live view. The picture in
the file is not changed by any of this.

**Native playback 14, 1 Jan (no freeze any more with the format fix; the height 1552 comes from a codec register;
fix candidate for it built, NOT camera-tested).**

Round of build `1888c2f9` (natplay 192 = probe + bit 128), logs and clip in
`developer/out/clips_20261231/nt_round10/`:

- Entry A (3840x2160 clip P1090653) plays. Entry B (new 2304x1728 clip P1090666, marked `48 00`): no freeze, the
  thumbnail shows with the toast "This motion image cannot be played". [camera]
- B gets the frame class now (slot 03 first caller `0xefd0a4`), the picture stage runs (interrupt sources 3: 7, 5: 2,
  6: 10, 8: 2) and the decoder is opened twice. [camera]
- `F` lines of B: the first format (source filter, chain `0xfed270` / `0xfed55c`) says 0x900 x 0x6c0, scan `0x100002`,
  rate 0xbb5; so the height in the format was 1728 all along, only the scan was wrong. Fix count 1. A has scan
  `0x100001`, rate 0x95d. [camera] Format + 0x50 is the frame rate x 100 (`0xfed0d8`): the camera takes the 2304x1728
  clip for 29.97 with two fields a picture, the file's sequence header says 24p frames. [disasm][file] Who writes
  that rate and scan into the stream record (player set-up `0xf90248`, record + 0x128 = rate code) is NOT found.
- The method 15 record of B still says 0x900 x 0x610. [camera]

Where 0x610 comes from [disasm]: unit method 19 (`0xef7ee4`) calls the library (`0x1a9f24` -> `0x1b03aa`), which reads
the stream stage's registers (core 0 `0x7c068000`, core 1 `0x7c078000`): + 0x108 high byte = macroblock columns - 1,
low byte = rows - 1; + 0x1ba bit 13 = two fields. Method 19 puts them in its result record (+ 0x48 scan, + 0x4c width,
+ 0x50 height). `0xe480cc` copies width and height of core 0's record to the decoder core (+ 0x24, + 0x28), and the
frame class hands them to unit method 15 (`0xefcfc0`). So the register's low byte was 0x60 (97 rows) where the file
says 108 rows (`avcC` sequence header read again by hand: 144 x 108 macroblocks, frames only; the first sample holds
no second sequence header). [file] The order of calls in the log is 14 (stream set-up), 19, 15, and only later 16
(stream start). The only code that writes register + 0x108 is the encoder's open (`0xd6e730` -> library `0x1a979c` ->
`0x1b333a`, from the size it is opened with). [disasm] Two explanations are open: (a) the stream stage reads the
sequence header itself and comes to 97 rows, (b) the register still holds what the encoder's open wrote for the
recording before. NOT decided; the next round reads the registers and plays the 2304x1728 clip once before any
recording of that power-on, which tells (a) from (b).

Probe 14 + fix candidate (natplay now 0 - 1023; NOT camera-tested; the interrupt source counts are gone for room):

| Bit | What |
|---|---|
| 64 | as probe 13 without the `I` lines, plus line `Q<core>` in the NE file: fix count, then register + 0x108 / + 0x1ba when method 14 returns, then when method 19 returns + 0x108 / + 0x1ba, + 0x06 / + 0x08, + 0x16 / + 0x13c, + 0x13e, the record's words 0, 1, 0x12 (scan), 0x13 (width), 0x14 (height as read), 0x15, and the record's address (two registers a word, the second in the high half) |
| 512 (needs 64) | fix candidate: when method 19 returns, a record with width 0x900 and height 0x610 gets height 0x6c0; no other record is touched, so other clips play as stock |

Nothing in firmware code is patched for bit 512 (it works in the method 19 stub of bit 64). The picture in the file
is not changed by any of this.

**Native playback 15, 1 Jan (the stale-register explanation is out; the decoder is torn down after the first stream
start; probe for the stream result built, NOT camera-tested).**

Round of build `3c5d32db` (natplay 704 = probe + bits 128 and 512), logs and clip in
`developer/out/clips_20261231/nt_round11/`. The clip (P1090667, 2304x1728, marked) was recorded, the camera switched
off and on, and played as the first thing after power-on: freeze, also at the next power-on. [camera]

- `Q0` / `Q1`: register + 0x108 is 0 when method 14 returns and `0x8f60` (144 columns, 97 rows) when method 19
  returns, on both cores, with no recording since power-on. So the value is not left over from the encoder
  (explanation (b) of playback 14 is out): the stream stage reports 97 rows itself. [camera] Register + 0x16 is
  `0x043f` on core 0 and `0x0427` on core 1 (bits 3 and 4 only on core 0, whose buffer starts with the sequence and
  picture headers: the buffer is 194 bytes longer than the sample, = the two headers of `avcC` with start codes).
  [camera][file] Register + 0x08 is `0x2203`: status code 0x22, low nibble 3. [camera]
- The fix of bit 512 was applied on both cores (count 2) and method 15 got 0x900 x 0x6c0. The call counts are the
  same as in round 10, where the clip gave the toast. Whether the freeze comes from the height or from playing right
  after power-on is NOT decided (two things changed in one round). [camera]
- Order of returns, 2304x1728 clip: open, 14, 19, 15, 20, 22, picture set-up, stream start on both cores (16), 20 on
  both cores, then slots 4 / 9 on core 1 and the close slots 11 / 17 on both cores, then the whole open again. The
  3840x2160 clip has 16 / 20 three times in a row and then the picture stage. So the camera closes the decoder after
  the result of the first stream start. [camera]
- "97 = row of the last slice + 1" was checked against P1090653: its slices start at rows 0, 17, .. 119 and the
  camera had 135 rows for it, so that rule does not hold. No table in the three firmware images holds 144 with 97 or
  2304 with 1552. [file][disasm] Why the stream stage says 97 rows is NOT found.
- File byte `PANA` + 0x39 is `0x11` in the 2304x1728 clips, `0x12` in P1090653 (3840x2160 24p) and `0x41` in
  P1090520 (3328x2496 30p). [file] It may be what makes the player take the clip for 29.97 with two fields; not
  checked in code.

Unit method 20 (`0xef7a24`, library `0x1b00c0`) reads the stream stage's result after a start: status code = register
+ 0x08 bits 8 - 13, its class from table `0x1030610` (codes 0x21 - 0x2e -> 1, 1, 1, 1, 2 .. 11). [disasm]

Probe 15 (natplay now 0 - 2047; NOT camera-tested; the `A` lines are gone and the `F` line is short, for room):

| Bit | What |
|---|---|
| 64 | as probe 14, plus lines `T<core>` in the NE file: for the first three calls of method 20 per core the result record's words 0 - 14 and the registers + 0x06 / + 0x08; `F` line = fix count, then scan, width, height, format + 0x50 of the first format |
| 1024 (diagnostic, with 512) | bit 512 acts only from the 4th playback entry of a power-on, so one round holds the same clip without and with the height fix |

Build `0cdfacd2` of probe 15 (natplay 1728) crashed the camera on entering playback with any clip, also a
3328x2496 clip that plays on earlier builds; no log was written. [camera] Desk check of its diff: the one new thing
that touches hardware is the read of the stream stage's registers + 0x06 / + 0x08 after method 20 returned; the rest
is a copy of 16 words from the caller's record and counters. [inferred] Build `7391a59f` reads no codec register at
all: `Q<core>` = fix count, then the method 19 record's words 0 - 5 and 0x12 - 0x17 (0x12 scan, 0x13 width, 0x14
height before the fix); `T<core>` = the method 20 record's words 0 - 15 (word 1 = class of the status code). The
register reads of build `3c5d32db` (after methods 14 and 19) are out too; that round's freeze may have come from
them, from bit 512 or from playing right after power-on, NOT decided. NOT camera-tested.

**Native playback 16, 1 Jan (the register height is not the blocker; the two-field frame rate code of the clip's
track record is the open difference; fix candidate for it built, NOT camera-tested).**

Round of build `7391a59f` (natplay 1728), logs and clip in `developer/out/clips_20261231/nt_round13/`: no crash, so
the crash of build `0cdfacd2` did come from reading codec registers after method 20. Entry A = P1090664 (3328x2496
clip of NOVA's Crop, plays), entries B and C = new 2304x1728 clip P1090668 (toast "This motion image cannot be
played", no freeze); no entry with the height fix. [camera]

- The clip that plays has record height 0x870 (2160) from method 19 although the file has 2496 (156 rows). So a
  register height below the file's (2304x1728: 1552) is not what stops playback, and the height fix of bit 512 is
  taken out. [camera] What the register's row count means is NOT found (156 -> 135, 108 -> 97, 135 -> 135).
- `T` lines: per core the first three method 20 results are picture kind 1, 4, 4 for A and 1, 4, 1 for B. In B the
  third is the first result after the decoder was closed and opened again (other sizes in words 4 / 5), not a third
  picture of one run: B's first run ends after the results of two pictures, as the order of returns showed before.
  Status class (word 1) is 1 in all of them, no error class. [camera]
- `F` lines: both clips have format + 0x50 = 0xbb5 (29.97); A comes with scan `0x100001` (frames), B with `0x100002`
  (two fields, turned by bit 128). [camera] `PANA` + 0x39 is `0x11` in both files, and their `PANA` headers differ
  only in sizes and the thumbnail, so that byte is NOT the cause (lead of playback 15 closed). [file]
- The scan comes from the sample's stream info (+ 0x1c = 1 -> two fields, `0xfed464` -> `0xfed0d8`), which follows
  the clip's track record (clip + 0x4c): + 0x11c width, + 0x11e height, + 0x128 frame rate code; the player's set-up
  `0xf90248` turns the code into frames / two fields with table `0x104da60` (codes 0 23.98, 1 24, 2 50 two fields,
  3 29.97, 4 59.94 two fields, 5 25; any other value counts as 59.94). [disasm] So the 2304x1728 clip's record holds
  a two-field code where the 3328x2496 clip holds 3. Who fills + 0x128 is NOT found (the record is copied through
  several structures; `0x269d2a` is one copy).

Probe 16 + fix candidate (natplay 0 - 1023 again; NOT camera-tested):

| Bit | What |
|---|---|
| 64 | unit vtable stubs as before; the first word of the player's clip set-up `0xf906b0` goes to a hook; NE file: `P` = fix count, calls, the track record's words + 0x11c .. + 0x13c of the first call, the clip's word 4; `S` = count and the LAST 64 returns; `T<core>` = number and four words of the LAST six method 20 results (word 1: nibbles = record words 0, 1, 2, 3, 11, 0x1e, top byte = byte 0x7c; then record words 4, 5 and the return value); `F` as before. No codec register is read |
| 128 (needs 64) | as before (format scan) |
| 512 (needs 64) | NEW meaning, fix candidate: in that hook a track record with 2304 x 1728 and rate code 2 or 4 gets rate code 3 before the set-up reads it; no other record is touched |

Bit 1024 and the `Q` line are gone. All words are compared with stock before the write and go back in recording live
view. The picture in the file is not changed by any of this.

**Native playback 17, 1 Jan (the clip's track record has another format class than a clip that plays; fix candidate
built, NOT camera-tested).**

Round of build `fe40483d` (natplay 704), logs and clip in `developer/out/clips_20261231/nt_round14/`: A = P1090664
(3328x2496, plays), B = new 2304x1728 clip P1090669 (toast, no freeze). [camera]

- `P` line = fix count (one digit), calls, then the record words. Fix count is 0 in both: the rate code (+ 0x128) is
  3 in both clips, so the rate code fix never acted and the rate code is not the difference. [camera]
- Track record, B against A: + 0x124 = 5 against 8, + 0x12c = 0 against 1, + 0x138 = 0 against 90000, + 0x13c
  (16 bit) = 0 against 3003. [camera]
- + 0x124 is a format class: the set-up (`0xf90318`, table `0x104da70`) takes classes 0, 3, 4, 6, 7, 8 as frames; for
  1, 2, 5 the kind follows + 0x134 (0 here). [disasm] That is where B's two fields come from.
- The two files were compared atom by atom (mvhd, tkhd, elst, mdhd, stsd, stts) and field by field in the sequence
  header: apart from times and counts only width and height differ; `PANA` headers the same. [file] So the class
  follows the picture size, and a file of 2304x1728 cannot carry another class by a field we write. The code that
  picks the class is NOT found (no table with 3328 and 2496 in the player's code; `0xdb96b4` and `0xce186c` hold the
  sizes for other uses).
- `S` and `T`: both runs end with the close slots; B has about nine pictures per core before the close and no
  error status from the stream stage. [camera]

Fix candidate (NOT camera-tested): natplay bit 512 (needs 64) has a new meaning: in the hook on `0xf906b0` a track
record with 2304 x 1728, class 5 and + 0x138 = 0 gets class 8, + 0x12c = 1, + 0x138 = 90000, + 0x13c = 3003 (the
values of the 3328x2496 clip) before the set-up reads it. No other record is touched. Playback side only: a fix in
the recording needs the code that picks the class.

**Native playback 18, 1 Jan (class fix acts and the two fields are gone at the source, toast stays; probe from the
close backwards built, NOT camera-tested).**

Round of build `dbcb8f7a` (natplay 704), `developer/out/clips_20261231/nt_round15/`: two 2304x1728 clips, no entry
with a clip that plays. Fix count 1 (class 5 -> 8 and the time values set), the first format now comes with scan
`0x100001` and bit 128 has nothing to do. The decoder runs frames, the stream results are normal, and the player
still closes after 2 - 9 pictures with the toast. [camera] So the format class was one real difference and not the
last one. The toast text is in the OSD resource (`osdover`, UTF-16 at `0x48ca30`); its message number and the code
that raises it are NOT found.

Note from playback 2: the value 5 in the track record is the "unknown size" answer of the size code `0xd5add4`
(natplay bit 1 makes 2304x1728 answer there as 3328x2496; bits 2 and 4 do the same in `0xecd6a0` and `0xecea1c`).
Those bits were only tried while the clip still got the two-field decoder class; they are a second way to the same
record values, at the place that makes them, and are open for a round of their own.

Probe 17 (natplay bit 64, NOT camera-tested): at the first and at the last call of the close slot 11 on core 0 the
code addresses on the caller's stack are kept (200 words up; 14 addresses, innermost first), lines `K` in the NE file
with the count of closes. Line `E` = count and first four reports of the natplay bit 8 hooks (decode filter error
report `0xe7b13c`: error, source line; failed open of the decode mode `0xdfd9dc`: bit 31 set), so bit 8 no longer
needs the card log of bit 16. A clip that plays also closes and opens the decoder several times, so the round needs
one entry with such a clip to compare the chains.

**Native playback 19, 1 Jan (first error code: the decode filter's time check for pictures of kind 3; probe and
bypass built, NOT camera-tested).**

Round of build `fb4e9814` (natplay 712), `developer/out/clips_20261231/nt_round16/`: A = P1090664 (3328x2496) plays
with bit 8 in; B = new 2304x1728 clip P1090672: toast, and one report of the decode filter: error `0xab010003`,
source line 0x6ed. The close chains (`K`) of A and B are the same stop path. [camera]

Line 0x6ed is the call at `0xe81234` in the decode filter's per-picture function [disasm]: r7 = the picture's time
(picture record + 0x18), r6 = a segment record (+ 8 start, + 0xc end, + 0x10 mode), `this[r8 + 0x58]` = a kept time
(set to the picture's time while kept + `this + 0x15c` is above it; set to 0 on a picture of kind 1). For a picture
of kind 3 (record + 0x7c) with a kept time that is not 0, the difference between kept time and picture time must be
15 or less (`0xe81210` - `0xe81220`), else the report. So the 2304x1728 clip fails a check on picture times, not on
picture data. Which unit the times have and where the clip's times come from (the track record's + 0x138 / + 0x13c
were 0 before the class fix, which sets them late, at the player's set-up) is NOT found yet.

Probe 18 + diagnostic (natplay now 0 - 2047; NOT camera-tested; `T` and `K` lines gone for room):

| Bit | What |
|---|---|
| 64 | the word at `0xe811f4` goes to a hook: picture time, kept time and kind (+ index << 8) of the first 8 and the last 8 calls, with `this + 0x15c` and the segment's start / end; lines `U` (count and the three values), `Uf` (first), `Ul` (last) in the NE file |
| 1024 (needs 64) | diagnostic: `0xe81220` `bls` -> `b`, the time check never reports; for every clip in playback |

**Native playback 20, 1 Jan (the time check is a drift between the clip's picture times and the filter's frame
duration; fix candidate built, NOT camera-tested).**

Round of build `27d66155` (natplay 1736), `developer/out/clips_20261231/nt_round17/`: A = P1090664 plays; B = new
2304x1728 clip P1090673: toast; the report of line 0x6ed is gone and the same error `0xab010003` comes from source
line 0x2072. [camera]

- Line 0x2072 is the call at `0xe7cf44`: the same check in a second function of the decode filter (kind 3 picture,
  kept time not 0, difference to the picture's time above 15; branch at `0xe7cf30`). [disasm]
- The kept time is the expected time of the next picture: picture time + `this + 0x15c` (`0xe7cdd4` - `0xe7cdf0`).
  `this + 0x15c` = `this + 0x158` x 100 / format + 0x50, set at `0xe7e1d0` - `0xe7e1e4` in the function the format
  hook sits on. [disasm] Both clips have 0xeaa = 3754 there (rate 2997). [camera]
- Picture times in the `U` lines: the 3328x2496 clip has 0x1776 (6006 = 2 x 3003) and 0x1d52 (7506 = 2 x 3753), the
  2304x1728 clip 0x1d4c (7500 = 2 x 3750). [camera] Reading [inferred, two values per clip]: the times are the track
  record's + 0x13c (3003) x 1.25 a picture for the clip that plays, and 3750 a picture for the 2304x1728 clip, whose
  record had 0 there when the times were made (bit 512 sets it later, at the player's set-up). Against the expected
  step 3754 that is 4 units a picture, above 15 after four pictures of kind 3: the close after 2 - 9 pictures.
- Both files have the same mdhd and stts values (24.000 a second); the camera plays the 3328x2496 clip on a 29.97
  time base all through, so its times and its expected step agree. [file][camera]

Changes (natplay now 0 - 4095; NOT camera-tested; `S` line gone for room):

| Bit | What |
|---|---|
| 1024 (needs 64) | diagnostic: now turns both branches of the time check (`0xe81220`, `0xe7cf30`) |
| 2048 (needs 64) | fix candidate: in the format hook a 2304 x 1728 format with + 0x50 = 2997 gets 3000 before `0xe7e1d0` reads it, so `this + 0x15c` = 3750, the clip's own step; no other format is touched. `F` line: second digit = count |

**Native playback 21, 1 Jan (the first picture must lie inside one frame duration; rate 3000 made the duration too
short; fix candidate rate 2400 built, NOT camera-tested).**

Round of build `197ef5ca` (natplay 2776), `developer/out/clips_20261231/nt_round18/`: A = P1090664 plays; B = new
2304x1728 clip P1090674: toast, `E0001 ab010003:000006ed`, rate fix counted once (`F01`). [camera]

- The 2304x1728 clips (P1090673 - P1090675) and a 24p 3328x2496 clip (P1090663) carry the same times: time scale
  360000, every picture 15000 (= 3750 at 90000, 24.00 pictures a second), first picture shifted by 45000, edit list
  start 15000. [file] (`P1090664_r120.MP4` in the clips folder is a 2304x1728 clip of an earlier numbering, not the
  3328x2496 clip of the rounds; that one was not copied.) The player gives the 3328x2496 clip other
  picture times (0x1d52 = 7506, 0xea8 = 3752, 0x4950 = 18768, 0x3aa6 = 15014: steps near 3753.75) and the 2304x1728
  clip the file's own times (0x1d4c = 7500, 0xea6 = 3750). [camera]
- `0xe8162c` - `0xe811ec`: when segment start (`r6 + 8`) <= picture time and segment start + `this + 0x15c` >
  picture time, the kept time becomes the picture time. Only then the check at `0xe811f4` - `0xe81220` runs. [disasm]
- 3328x2496 clip: kept time = picture time 0xea8 at the first kind 3 picture, so `this + 0x15c` was above 3752
  there (3754 in the `U` header). 2304x1728 clip: kept time 0xbb8 = 3000 against picture time 3750, so
  `this + 0x15c` was 3000 (= 90000 x 100 / 3000, the rate the fix of build `197ef5ca` wrote), the kept time was
  not replaced and the check reported. [camera] + [inferred]
- `this + 0x15c` has a second writer: `0xe7dda0` (stores at `0xe7ddf0`) reads the format of the input pin
  (`this + 0xc8`, through `0xe7d9d0`) and uses the same formula. That is where 0xeaa = 3754 (rate 2397) in the `U`
  header of both clips comes from; the format hook at `0xe7e180` sees rate 2997 in both clips. [disasm] + [camera]
  Which writer acts last before the first kind 3 picture is not measured yet.
- Every picture inside the 15 limit sets kept time = picture time + `this + 0x15c` (`0xe7cdd4` - `0xe7cdf0`), so a
  frame duration of 3750 or 3754 both stay inside the limit for picture steps of 3750. [disasm]

Build `f09535285b4eb1d086ccc9a0c9206862086c0742976b4016fac6ca4ad934b0bb` (`developer/out/natplay23c/`):

- natplay bit 2048 now writes rate 2400 (was 3000) into a 2304x1728 format with rate 2997: 90000 x 100 / 2400 =
  3750 = the clip's own picture step. The value is fixed for 24p; other frame rates of the Native probe need their
  own rate.
- `U` header: calls, `this + 0x15c`, `this + 0x158`, segment start (all of the last call). `Uf`/`Ul` rows: picture
  time, kept time, picture kind in the low byte with `this + 0x15c` of that call above it (`000ea603` = kind 3,
  frame duration 0xea6).
- Default build unchanged: `c541027097a50682700817b828c490b6e81a73f8973d50dc77b92fd284b23ca1`.

**Native playback: SOLVED for 2304x1728 and true 1:1 at 24p / 25p / 30p (1 Jan, owner's camera; true 1:1 30p once
toasted in one order, see the table; natfix4 passed that order on 1 Jan).** Camera state of the `NATIVE_PROBE` test
builds (the default build records true 1:1 since 2000f97):

| Native form | 24p | 25p | 30p |
|---|---|---|---|
| 2304x1728 (`nat 47`, tag N2f; 0.35 % enlarged) | records, plays (P1090675, natfix1) | records, plays (P1090676, natfix1) | records, plays (P1090677, natfix1) |
| true 1:1 2296x1722 (`nat 987`, tag N3db) | records, plays (P1090679, natfix2) | records, plays (P1090682, natfix2) | records; plays with natfix3 `72edd715` (P1090683, browsed after 25p / 24p clips, `E0000`); toasted once with natfix2 (played fresh after a 25p clip); natfix4 `1c9d8b22` to confirm that order |

First 24p result (owner: the 2304x1728 clip plays to the end, speed right, no stutter): Round of probe build `f0953528` (natplay 2776), `developer/out/clips_20261231/nt_round19/`, clip
P1090675: `E0000`, class fix counted (`P2`), rate fix counted twice (`F02`), scan fix not needed (count 0), every
kind 3 picture has kept time = picture time with frame duration 0xea6. [camera]

The chain of causes, in the order the player meets them:

1. The recorder and the player know a picture size by a code (`0xd5add4`); 2304x1728 has none (code 5). The player's
   track record of such a clip is format class 5 with no time values; class 5 is decoded as two fields. The camera
   freezes or shows "This motion image cannot be played". [disasm] + [camera]
2. With the record set to class 8 (frames) the format reaches the decode filter as frames, and the filter's time
   check reports error `0xab010003` (source lines 0x6ed and 0x2072): the format's rate is 2997, so the frame duration
   `this + 0x15c` is 3003, while the pictures of a class 5 clip carry the file's own times (24p: 3750 a picture). The
   first picture after the key picture must lie inside one frame duration of the segment start, and every next one
   within 15 of last picture time + frame duration. [disasm] + [camera]
3. With the frame duration equal to the clip's picture step the check passes and the clip plays. [camera, 24p]

Fix in the source (`developer/src/opengate.c`, block `NATIVE_PROBE && !NAT_PB`, tick `natfix_tick`; no NOVA.CFG key,
no log): three code hooks, in only while the camera is in playback, stock words checked first (firmware 1.6 words;
on another version nothing is written), put back on leaving playback.

| Hook | Change for a 2304x1728, 2296x1722 or 2288x1712 clip |
|---|---|
| `0xf906b0` player clip set-up | track record class 5 with + 0x138 = 0 gets class 8, + 0x12c 1, + 0x138 90000, + 0x13c low half 3003 |
| `0xe7e180` decode filter format set-up | scan `0x100001` if it is not (kept for safety: with the record change it arrives so in two rounds); rate 2997 becomes 9000000 / picture step, 2400 before a step is known |
| `0xe811f4` time check | the first picture of a clip (kind 1, time 4000 - 10000) gives the picture step = half its time; the step goes into `this + 0x15c` of that filter at every call |

- Rate from the clip: in every 24p, 25p and 30p file of this encoder the first picture's time is two picture steps
  (ctts 3 steps, edit list 1 step: P1090512 15000 / 360000, P1090515 3600 / 90000, P1090516 3003 / 90000). [file] So
  24p gives 3750, 25p 3600, 30p 3003. 25p and 30p camera-tested with 2304x1728 (P1090676, P1090677).
- The record's time values stay 90000 / 3003 for every rate: the camera's own record of a 24p 3328x2496 clip holds
  the same 3003, so the record does not follow the clip's rate in stock either. [camera, `P` lines]
- Sizes: the build without `NATIVE_PROBE` has no Native recording and no fix; its release is unchanged
  (`c541027097a50682700817b828c490b6e81a73f8973d50dc77b92fd284b23ca1`, 479984 B NOVA.BIN, payload end 0x90dbb4).
  `NATIVE_PROBE` build with the fix (`developer/out/natfix1c/`,
  `ffaae1576577f764b16fdfdd427e11648fa621f830118ecc2712e9fa154f1d43`): 483520 B NOVA.BIN, 475280 B payload, payload
  end 0x90e9b4 of 0x910000. The probe (`NAT_PB=1`, natplay bits) still builds and is unchanged (`f0953528`).
- Without `NAT_PB` a fresh clip gets the playable mark of every open gate clip (`48 00`, as natpb 0).

Still to check: the thumbnail grid and the calendar view with a Native clip, fast forward / rewind / frame step /
slow play, a clip resumed in the middle (the step is only measured at a clip's first picture; until then the last
measured step or 2400 acts), delete and protect from playback, HDMI playback, firmware 1.61 (words not compared), and
true 1:1: `nat 987` (2296x1722 picture, crop in the SPS) records with this build if the encoder accepts the width;
which size its track record carries is not known, the fix accepts 2304x1728 and 2296x1722. The cut to whole
macroblocks (2288x1712, no scaling) is not built: it needs its own resizer, encoder and stripe values.

**True 1:1 (31 Dec night, owner: the file must hold exactly the read pixels; NOT camera-tested).** The 2x2 read of the
4592x3444 window delivers 2296x1722, so the 2304x1728 of the probe is a 0.35 % enlargement. The shipping form is a
2296x1722 picture in the same 144x108 macroblock frame, cropped in the SPS (right 8, bottom 6 pixels), as 1920x1080 is
coded in 1088 rows. Desk: the camera hands the encoder 1080, not 1088 (`0x24d9be`), and the rate controller's list is
keyed by the real sizes (1080, 540, 480), so the encoder crops rows by itself. No camera mode has a width that is not a
multiple of 16. [disasm] `nat 1` alone put the smaller picture top left in the 3328x2496 frame without shear, so the
resizer's output stride follows the frame, not its own width. [camera, earlier] New `nat` bits:

| Bit | What | Words |
|---|---|---|
| 128 | rate controller: the 3328x2496 list entry answers for every size that reaches it (2296 is not an ARM immediate, so the two branches go) | `0xdb9750`, `0xdb975c` |
| 256 | the resizer writes 2296x1722 (needs bit 1) | values of `0x18d8b8`, `0x18d8be` |
| 512 | the encoder / recording size is 2296x1722 (needs bit 2; use 128 in place of 4) | values of `0x24d9a4`, `0x24d9aa` |

`nat 271` (15 + 256, tag `N10f`): file 2304x1728 with the 2296x1722 picture top left and 8 columns / 6 rows of
margin; not a shipping form by itself (no crop in the file) but it shows the unscaled picture is right. `nat 987`
(1 + 2 + 8 + 16 + 64 + 128 + 256 + 512, tag `N3db`): the shipping form if the encoder accepts the width and writes the
crop; may hang at record start. For the playback freeze nothing changes: 2296x1722 is also a size `0xd5add4` does not
know (code 5), the stripes and the coded frame are the same; it needs the same fix (natpb 7). [inferred]

The level byte sits after 0x64 0x00 in the SPS, so no 00 00 pair arises and the length stays; the pictures carry no
SPS of their own. Probe build 31 Dec: release payload `_end` 0x90e9b4 (the test flavour is over the limit; unused).

Other sizes follow the same recipe: a size the resizer can deliver, `0x24d982`, one rate controller list entry and the
stripe records {first rows = MB rows / 2 rounded up, 0} {the other rows, first rows x MB width}. Crop Native 4128x3096 (258x194 MB =
50052) is 1.36x the level 5.1 frame size (36864) and 1.5x the largest stock picture, so it also needs larger
reference and stream buffers: not covered by this probe.
**9:16 dropped (19 Dec, user decision).** Turning the camera gives native 2160x3840; a 9:16 mode would read at most
~1940x3448 of the landscape sensor (upscaled) and hit the same encoder size blocker as Native. Open gate 4:3 cropped
to 9:16 (~1404x2496) covers vertical from one clip; a 9:16 frame guide comes with step 3.

"Estimated" rows come from the throughput, not a direct measurement.

Measured 19 Dec by image registration (SIFT + RANSAC, 100+ matched points per pair, tripod, same scene): native 4K 24p
(P1080278) and native 4K 30p (P1080279) have the identical field of view; open gate 24p (P1080280) has the same width
(100.0 %) and 133.4 % of the height. So native 4K reads 4128x2322 at both rates (287 Mpx/s at 30p, the stock rate), and
the 4:3 30p crop (3568 wide) was 86 % of the native width.

Open gate at native width (4128) per rate, within the proven <= 307 Mpx/s: 24p 4:3 (works); 25p 3:2 4128x2752
(284 Mpx/s, safe) or 4:3 (319 Mpx/s, between proven 307 and tearing 380: needs a test); 30p at most ~4128x2480 (+7 %
height, little use). More at 30p needs a reduced readout of the whole sensor.

Sensor readout modes (19 Dec, mode table 0x6fd57c = {id, descriptor} for 11 modes; factors = descriptor +0x12..+0x18):

| Mode | Factors | Delivers | Used for |
|---|---|---|---|
| 0, 1 | 1:1 | 4644x3506 | full resolution (1 = the 24p open gate chain) |
| 2 | 2x2 | 2320x1352 (16:9 strip, ~4640x2704 of sensor) | FHD 24/25/30/50/60p (LVM 26/27/28) |
| 4 | 2x2 | 2320x1750 (whole sensor, 4:3) | photo live view, LVM 2/18/19 at 40/30/25 fps |
| 3, 5, 6 | 3x5, 3x9, 3x20 | 1547 wide | high-speed / AF modes |
| 7 | 1:1 | 4644x1324 strip | probably Extra Tele Conversion |
| 8 / 9 / 10 | 1:1 | 2400 / 2600 / 2740 rows (8 = 4K 30/25p, 9 = 4K 24p, 10 = full-width 30/25p, camera id 0xd) |

FHD is a 2x2-reduced 16:9 strip (crop 1.28 for 4:3, as measured with full1), not the whole sensor and not line skipping.
A whole-sensor 4:3 reduced readout exists (mode 4); its 30p timing row (4, 2997) is stock, a record test is open. The
only 4:3 file sizes are 640x480 and 3328x2496 (no 1440x1080 / 1920x1440 in the YUV switch), so mode 4 would be upscaled
1.43x. The sensor line time is fixed: VMAX x rate = about 85.7k lines/s (2860 at 29.97, 3402 at 25, 3575 at 23.976).

30p 3:2 tests (19 Dec, Rec Quality 4K 30p -> key 0x93 3504x2336, opengate.c W32), hand-wave motion test, seams counted
per frame (straight hard edges in smooth areas; native P1080292 and 24p open gate P1080293 both 0):

| Build | Readout | Width / height vs native 4K (SIFT) | Mpx/s | Result |
|---|---|---|---|---|
| og32a | key 0x93 only (sensor mode 8) | 84 % / 99 % (1:1 crop) | 245 | clean, no gain |
| og32b | mode 10 (LVM 22 -> 34), 4056x2704 | 98.3 % / +16.5 % | 329 | 35/315 frames purple (white balance) in bursts |
| og32c | mode 10, 3920x2614 | 95.0 % / +12.6 % | 307 | stale tiles in 92 frames, all after ~13 s of recording |
| og32d | mode 10, 3792x2528 | ~92 % / +9 % | 287 | 1 stale-tile frame in 55 s; rare left/right half offset at the centre seam in fast motion |

At the same Mpx/s 24p holds (306, P1080293 clean) and 30p does not (307 degrades after ~13 s): 30 fps adds a per-frame
cost. 287 Mpx/s (the native 4K 30p rate) is the practical 30p limit.

3:2 at 25p and 24p (31 Dec, built, NOT camera-tested; opengate.c, P_32 split into key / common / rows / window parts):

| Set | Key | Sensor | Window (default) | Other windows (compile switch) |
|---|---|---|---|---|
| 3:2 25p | 0x93 (chooser 0x2ceffa, as 30p) | mode 10 through LVM 35 (rows 0x6f82ec / 0x6f851c 0x17 -> 0x23, shared with 16:9 full width 25p) | 3792x2528, 1.21x, 240 Mpx/s | `OG32_25_WIN` 1 = 4056x2704 (1.13x, 274), 2 = 4104x2736 (1.12x, 281) |
| 3:2 24p stage 1 | 0x94 (chooser 0x2cf1b6 0x2079 -> 0x2094; class word 0x536d38 3 -> 1) | stock mode 9, no LVM change | 3888x2592, 1.18x, 242 Mpx/s | `OG32_24_WIN` 1 = 3792x2528 |
| 3:2 24p stage 2 (`OG32_24_STAGE` 2) | 0x94 | mode 1 full height, the 4:3 Crop 24p chain (LVM 36, timing row 22, rec_c24, sensor window case 5) | 4128x2752, 1.11x, 272 Mpx/s | `OG32_24_WIN` 1 = 4368x2912 (1.05x, 305) |

Key 0x94's record (live 0x536d34: id 0x94, class 3, rate code 5, size class 7, engine mode 0x28 / 0x28, tag "EB") was read
from the RAM dump only. `k94_ok()` checks id, class and mode on the camera; if they differ the 3:2 24p set is not offered
and none of its words is checked or written, so the other sets keep working. The Image Area Crop label and the tag
show the factor of the set for the Rec Quality set. The frame guide follows the set's aspect (`og_asp_cur`).

1:1 "no scaling" sets (31 Dec, owner-approved, built; opengate.c, switch `OG_11`, default 1; camera-tested by the owner 31 Dec:
4:3 at 24p, 25p and 30p (30p: a 34 s clip) and 3:2 at 24p; 3:2 25p / 30p 1:1 not camera-tested; since 1 Jan 2027
Image Area Full Sensor 2.3K has an effect with 16:9 full width, see "16:9 Full Sensor" above):
Image Area gets a fourth choice, "1:1" plus its crop factor against the sensor width (the same reference as the Crop
label). The sensor window is the file size, so the resizer neither enlarges nor reduces. 4:3 and 3:2 only. With Open
Gate 16:9 full width Image Area has no effect, 1:1 included (note "Image Area: no effect with 16:9 full width", empty
preview), and 16:9 full width stays 24p / 25p.

Camera findings 31 Dec:
- 4:3 1:1 24p recorded fine: P1090510 / P1090511, 3328x2496.
- Native probe `nat=15`, Full Sensor 4:3 24p: recorded 2304x1728 cleanly (P1090512, 42 s, 1008 frames, clean decode on
  the PC). In-camera playback freezes the camera when it opens such a clip (see "Native playback, 31 Dec").
- 16:9 1:1 removed 31 Dec (owner): a 3840x2160 window is narrower than the camera's own 4K (4128 wide) and adds no
  detail. It was the picker's stock 3840x2160 branch (cbz `0x1279b6` -> nop) with the crop ratio `0x128308` and width
  pair `0x1b5092` following (`OG11_AUX`), 4K 24 / 25 / 30p on the stock rows; code in git before this change (dcdcebc).

| Set | Window = file | Crop | Mpx/s | Chain |
|---|---|---|---|---|
| 4:3 1:1 24p | 3328x2496 | 1.38 | 199 | the Crop 24p set (mode 1, LVM 36) with the smaller window |
| 4:3 1:1 25p | 3328x2496 | 1.38 | 208 | new set: key 0x95 + the 4:3 picture path + mode 10 through LVM 35 (rows of 3:2 25p) |
| 4:3 1:1 30p | 3328x2496 | 1.38 | 249 | new set: key 0x95 + the 4:3 picture path + mode 10 through LVM 34 (rows of 3:2 30p) |
| 3:2 1:1 24 / 25 / 30p | 3504x2336 | 1.31 | 196 / 205 / 246 | the three 3:2 Crop sets with the smaller window |

- Window words are no longer table constants: `V_W` / `V_H` build the movw from the set's numbers (`MOVI`, checked at
  compile time against the words of the camera-tested builds). 1:1 writes the same sites as Crop with the file size.
- Stock mode 8 (4K 25 / 30p) has 2400 rows, too few for 2496: hence mode 10 for 4:3 25 / 30p. The sensor window case 5
  words moved from the 4:3 picture path to the LVM part (modes 1 / 4 only), so the mode-10 sets leave case 5 stock, as
  the camera-tested 3:2 30p set does.
- Emulated check (unicorn, opengate.c with RAM stubs): every earlier set writes byte-identical words and restores
  exactly, before and after the table change (parts by number, records in one array).
- Tag / toast: `OPEN GATE 4:3 · 1:1 1.38x · 24p` over `3328x2496 > 3328x2496 · NATIVE`; GATE row `4:3 1:1 1.4×`.
- Size: release payload `_end` stays 0x90fdb4 (`__data_end` 0x89935c, 256 B above eea0a25's; 164 B before the next
  0x200 step). `-DOG_11=0` leaves the choice, its sets and its code out: `_end` 0x90fbb4 (`__data_end` 0x89919c, 192 B
  below before). The `OSFHD_PROBE` build fits only with `-DOG_11=0` (`_end` 0x90ffb4). (1 Jan: the `OSFHD_PROBE`
  switch and the `osfhd` key are gone; the FHD row is in the default build.)
- Camera test per set: two cold-boot 60 s motion runs, playback in camera, file size on the PC, a round object stays
  round, field of view against Crop (4:3 0.81x, 3:2 0.92x at 25 / 30p and 0.90x at 24p).

Mode 4 record test og34a (key 0x95, all 4K 30p rows -> LVM 18, raw/capture 2304x1728): mode 4 did not engage. P1080296
was a 1:1 crop of about 56 % x 74 % of native 4K, first frame garbage, crop position jumping per frame. LVM 18 is a
photo live-view entry (drive 0x1000000d, family 1; a994 {2,0}), not a movie one. In progress: og34b builds a new LVM 37
the way the 24p LVM 36 is built (sensor mode 4, 29.97, a994 {3,1}, movie drive 0x40000024) and points the 4K 30p rows
at it. Sensor setup reads its mode through 0x297e72 (LVM struct +0x24 -> 0x6f86a4 table), callers 0x1119c4..0x111a44;
the camera id comes from 0x297704 (0xa/0xb/0xd = 4K rows).

Mode 4 / 2x2 record tests, 19 Dec (live LVM readout on the Open gate tag: a b.w hook on 0x297e72 lists every LVM
other than 0 used since apply; live view itself uses LVM 4 (mode 5) and 6 (mode 7), the record LVM appears at start):

| Build | Path, LVM | Result |
|---|---|---|
| og34b | 4K 30p, LVM 37 = mode 4, movie drive 0x40000024, stock mode-4 timing | 37(4) engaged; purple, crash ~20 s, stop dead |
| og34c | same + guessed mode-4 movie record/sub-table at 29.97 | greyscale then purple, crash ~20 s |
| og34s2 | 4K 30p, LVM 37 = stock FHD mode 2 at 59.94 (drive 0x40000005) | 37(2); glitches 30 s, crash 35 s (60 fps into a 30p path) |
| og24s | 4K 24p, LVM 36 = stock FHD mode 2 at 23.98 (drive 0x40000008) | 36(2); 45 s clean, stops (P1080306) |
| og24m4 | 4K 24p, LVM 36 = mode 4, new timing row (4, 2398), mode-4 record + FHD 24p sub | clean stop, blue = 0 (P1080307) |
| og24m4b | same, FHD 24p record 0x6fbedc as is | normal colour, clean stop (P1080309) |
| og24m4c | same, capture 4592x2584, raw 2296x1292 | same view (P1080311) |

Findings: mode-4 timing records (rows 4 / 12) have no movie sub-table (record +0x1c = 0); the record field set of
the FHD 24p record fixes colour. Field of view (P1080311 vs native P1080308, 69 SIFT inliers, full affine): 55.8 % x
55.7 % of native, stretched 1.34x vertically = the raw size 2296x1292 in 1:1 sensor pixels. The capture request change
did nothing. So in the 4K record chain the readout is 1:1 whatever the sensor mode; the 2x2 reduction of FHD comes from
the FHD chain (quality key / engine modes), not from the sensor mode number.

Correction (same day): 0x127846 returns one size, the readout window in sensor pixels (FHD 16:9 = 4128x2322 at
0x127988); r7 / sb there are scale references for types 7 / 8 only, so the "capture request" patches did nothing.
The sensor mode does the 2x2 reduction. Follow-up tests (4K 24p path, LVM 36 = mode 4, timing row 22 = (4, 2398) -> a
copy of the FHD 24p record 0x6fbedc):

| Build | Change | Result vs full-sensor photo (P1080314 / P1080318) |
|---|---|---|
| og24m4d | window 4592x2584 | 100 % width, rows to ~3179 only, bottom 12 % torn (P1080312) |
| og24m4e | sub-table rows 1316 -> 1716 | no change (P1080313) |
| og24m4f | sensor window case 0x14321e widened | no change (P1080316): mode 4 does not use that case |
| og24m4g | drive 0x40000008 -> 0x1000000d (mode 4's own) | no tear, 100 % x 75 %, 36 s clean (P1080317) |
| og24m4h | window 4592x3444 | **whole sensor: 99.9 % x 99.9 %, aspect 1.001, 0 torn rows, 1 seam frame of 648, stops normally (P1080319)** |

So 24p true open gate works: mode 4 (2x2), drive 0x1000000d, FHD 24p record and sub-table, window 4592x3444 ->
3328x2496 (upscaled 1.45x, 2296x1722 delivered, 95 Mpx/s). Next: the same at 29.97 in the 4K 30p path.

og30m4a (4K 30p path, LVM 37 = mode 4 29.97, drive 0x1000000d, timing row 12 -> FHD 24p record copy with VMAX 2988 /
0x0a 781, sub rows 1716 + mode 8 29.97 fields, window 4592x3444): first recording after boot crashed before 20 s
(P1080320.mdt, 0 bytes). After a reboot and one 24p recording, three 30p clips were clean: P1080323 (6 s), P1080324
(17 s), P1080325 (45 s, 1350 frames, stopped normally): 99.9 % x 99.8 % of the full-sensor photo, aspect 1.001, 0 seam
frames. Follow-up: 30p straight after boot crashed at 20 s; after a 24p recording, 30p crashed at 41 s: a crash after
a variable time (20-45 s), not a first-recording one. Suspect: sub-table 0x4a, which doubles at the 29.97 / 59.94
family in every stock table (1:1 0x12 -> 0x24; 2x2 0x25 -> 0x4b) and was left at the 23.98 value 0x25. og30m4b: 0x4b. Result: same 20 s crash
(boot straight to 30p, MF). Audio vs video length in P1080325 (45.08 vs 45.05 s) matches native: no frame-rate drift.
og30m4c (the 29.97 readout + timing in the 3:2 key 0x93 path that runs 55 s with mode 10): same 20 s crash, so the
29.97 timing values are the cause, not the key 0x95 chain. og30m4d bisect: the working 24p sub-table, only the record's
VMAX 2988 / 0x0a 781 at 29.97. Result: same 20 s crash, so the record is the cause. og30m4e: 0x0a back to 792, only VMAX 2988. Result: crash at 20-22 s. Difference left with the working 24p: 24p
uses a new timing row 22, 30p overwrote row 12 (4, 2997), the one photo live view (LVM 18) uses. og30m4f: row 12 stock,
30p gets its own row 22 (4, 2996) and LVM 37 fps x100 2996. Result: crash at 22 s.

Readout time (rolling-shutter skew of a vertical edge in pans, lean vs per-frame shift, linear fit over both pan
directions so camera tilt cancels): native 4K 24p (P1080336) 24.6 ms +- 0.6, whole-sensor 2x2 24p (P1080335) 17.7 ms
+- 0.6. The whole-sensor 2x2 readout fits well inside a 33.4 ms 30p frame: sensor timing does not cap open gate at 24p.

The LVM tables run to 58 slots, not 38, and there are two more per-LVM tables (8 B each): 0x6f8b2c ({2,1} almost
everywhere, {3,1} at LVM 6) and 0x6f8cfc. 0x6f8cfc +4 is a frame-rate class on the video LVMs: 3 = 30/60 (LVM 22, 26,
34), 4 = 25/50 (LVM 35), 5 = 24 (LVM 24, 28). Free slots 36 and 37 both ship {1,5}: right for the 24p set at 36, wrong
for the 30p set at 37. og30m4g: 0x6f8e28 (slot 37 +4) 5 -> 3.
Result: one clean run, P1080337 straight after boot: 3328x2496 29.97p, 51 s, 1530 frames, 0 seam frames, audio = video
length, stopped normally. og30m4h: the bisect leftovers back to the 29.97 values (record 0x0a 781, own sub-table with
the 29.97 fields), rate class kept.
og30m4h: crash at 19 s (a photo taken first). og30m4g again, cold boot, nothing first: glitches at 17 s, crash at 19 s.
So og30m4g's clean run was luck, like P1080325: **30p whole sensor still crashes at 17-22 s**, with the odd long clean
run. The rate class patch stays (it matches the stock pattern) but is not the fix. Rule from here: "fixed" = two clean
45 s+ runs, each from a cold boot. The glitches grow (purple flashes > noise > freeze): a pipeline falling behind.
Mode 4 24p works, mode 10 30p (3:2, more raw pixels, downscaled) works; mode 4 30p fails, and it is the only one that
upscales (2296x1722 -> 3328x2496). og30m4i: the LVM diagnostic hook off (og_diag 0), tag back to its normal text, to rule
out load from the hunt itself.
Result: crash at about 20 s, so the hook is not it. og30m4j: the same mode 4 29.97 readout in the FHD 30p path (qid 0x14,
rows 0x6f842c / 0x6f8468 LVM 26 -> 37), file 1920x1080 (4:3 squeezed): downscale instead of upscale. Two clean
cold-boot runs = the upscale to 3328x2496 at 30p is the limit; a crash = mode 4 at 29.97 itself.
Result: glitches at 16 s, freeze at 19 s (also at shutter 1/100 in M, so exposure length is ruled out). Mode 4 at 29.97
fails whatever the output size, aspect, record, sub-table or key: 30p whole sensor 2x2 is blocked for now.
og25m4a: whole sensor at 25p. Rec Quality table (flash 0x80d9a0, 32 B entries {qid, format, res, rate, ..}): 4K MP4
0x28 = 30p, 0x29 = 25p, 0x2d = 24p; FHD 0x12 60p, 0x13 50p, 0x14 30p, 0x15 25p, 0x35 24p. 4K 25p rows 0x6f82ec /
0x6f851c (LVM 23, mode 8) and 0x6f85f8 (LVM 35, mode 10) -> 37. W30M is shared (og_rate_fix sets aspect qid 0x29,
fps 25, fps x100 2500, rate class 4, timing row 22 rate 2500, record = og24m4h's with VMAX 3582). .data is at its 8 KiB
limit: W34 / W30T / W30F are out of the build.
Result: glitches at 18 s, crash at 21-23 s. So 25p fails like 30p; only 24p (LVM 36, key 0x96) survives.
og25m4b: W30M (25p and 30p) moved to LVM slot 36, the slot the working 24p uses (class 5 -> 4 / 3 at 0x6f8e20).
Result: **25p works.** P1080344 (52.8 s, 1320 frames) and P1080345 (54.7 s, 1368 frames), both 3328x2496 25p, 0 seam
frames, stopped normally. So LVM slot 37 itself caused the 17-22 s crash, not the rate: some table or runtime state
indexed by LVM that is wrong for 37 and right for 36 (not 0x6f86a4 / 0x6f878c / 0x6f8800 / 0x6f8874 / 0x6f8a44 /
0x6f8b2c / 0x6f8cfc, all patched or equal). Every 30p mode-4 test so far ran in slot 37. Next: 30p in slot 36 (this
build). Tag: first showed "24p crop 1.11" after the frame-rate switch, right text after setting Rec Quality again.
30p in slot 36, run 1: P1080346, 3328x2496 29.97p, 46 s, 1380 frames, stopped normally; the 11 flagged seam frames are
a hand moving through the frame (checked by eye). Needs a second cold-boot run before it counts as working.
Run 2: P1080347, 3328x2496 29.97p (30000/1001), 62.6 s, 1875 frames, stopped normally. **30p whole sensor works.**

**Whole-sensor 2x2 open gate (sensor mode 4, LVM slot 36): 24p, 25p and 30p all record 3328x2496 4:3, confirmed.**
P1080347's 32 flagged seam frames: all hand / headphone motion or static frames that look clean (checked by eye).
Open: the user saw Synchro Scan stop cancelling LED banding about 11-12 s after the hand left the frame. Not visible in
sampled frames; a stationary ~63-row ripple (~0.5 %) sits in the cup area throughout. Suspect: the shutter -> lines
conversion uses the timing record's line time, and our record is a hybrid (FHD 24p record, mode 4 drive).
Follow-up, same scene and lights: P1080348 (open gate 30p) and P1080349 (native 4K 30p) both show no banding burst
(user, by eye). Parked: seen once (P1080347 ~12.4-13.3 s, ~1 %, about one second), not reproduced. Revisit if testers
report it.
Also open: one boot freeze on the "!" screen.

Open gate menu (19 Dec, b2f7b2c): rows Open Gate (Off / 4:3 / 3:2) and Image Area (Auto / Crop / Full Sensor); tag, toast,
menu preview and S9 help built from one descriptor; sensor diagram drawn from numbers. Run 1 (menu1 build):
P1080350 3:2 Auto -> Crop 1.21x 30p, 3504x2336 29.97p, 65 s, 1950 frames. P1080351 4:3 Full Sensor 24p, 3328x2496
24.00p, 49 s, 1176 frames. P1080352 4:3 Full Sensor 30p, 3328x2496 29.97p, 53 s, 1575 frames. All frame counts match
the length. Image Area Crop <-> Full Sensor without reboot: tag follows. 25p not run (needs Frame rates + 25p / 50p
and a restart). Bug: with Open Gate Off the preview still drew the 4:3 set; fixed in menu2 (Off = dashed 4K 16:9 box,
"OPEN GATE OFF").
Run 2 (menu2): Off preview correct (dashed 4K box). P1080353 4:3 Crop 24p, 3328x2496 24.00p, 55.5 s, 1332 frames.
P1080354 4:3 Full Sensor 25p, 3328x2496 25p, 47 s, 1176 frames. Peek bar and 3:2 diagram fine. Bug: preview note text
ran into the card caption; menu3 caps the diagram height so three lines fit above it.
Run 3 (menu3): NOVA preview (3:2: Sensor / File / oversampled) and S9 help diagram (4:3 Full Sensor, 2x2 checker) correct.

Why the file is 3328x2496 and not the 4128x3096 the sensor reads:

- **Encoder frame size.** H.264 level 5.1/5.2 allows at most 36,864 macroblocks (16x16) per frame, about 9.4 MP.
  4128x3096 is 258x194 = 50,052 macroblocks, over the limit. 3328x2496 is 208x156 = 32,448, inside it.
  Stock 4K 3840x2160 is 32,400.
- **Fixed output sizes.** The resizer only knows the sizes in the YUV size switch 0x18d838: 640x480, 1280x720,
  1920x1080, 3840x2160, 3504x2336, 3328x2496, 2880x2880 and 4096x2160. 3328x2496 (the 4K Photo 4:3 size) is the largest
  4:3 entry.
- **Downscaling is the better result.** The resize averages 4128 sensor pixels into 3328 file pixels. The picture is
  sharper and less noisy than a 3328x2496 read straight off the sensor.
- **Larger 4:3 file.** About 3520x2640 (220x165 = 36,300 macroblocks) is the largest 4:3 size inside the encoder limit,
  +6 % per side. It is not in the size table. Getting it means patching a new resizer entry, and whether the hardware
  accepts it is unknown (work order step 7, "Native").

Why the crop is 1.11 and not the full sensor: the readout and processing path handles about 300 Mpx/s.

| Readout | Rate | Result |
|---|---|---|
| Stock 4K 30p | 287 Mpx/s | clean |
| 4K Photo 30p, 3568x2676 | 286 Mpx/s | clean |
| 4128x3096 @ 24p | 307 Mpx/s | clean |
| 4592x3448 @ 24p (full sensor) | 380 Mpx/s | bottom quarter torn in 61 of 95 frames (og15) |

The 4K Photo mode is cropped for the same reason. Full-sensor 4:3 is only possible with a reduced readout (FHD path,
about 1800x1352 raw), which is planned as Image Area "Full".

The camera cannot play open gate clips back yet; they play on a computer. After recording, the GX80 "24.00p" repair
(expo.c c24_fix_poll) still runs and rewrites the clip. The clips still decode cleanly; this is to be revisited at step 9
(playback).

LCD shape (step 2, tested on the camera, clip P1080251: 3328x2496, 4:3, 264 frames clean): with open gate the LCD
showed the 4:3 picture stretched into the 16:9 window. Two changes, both only while open gate is applied:

- **Before recording:** the live-view format chooser's call at 0x271386 goes to NOVA. It returns 0x123 (the 4:3 family)
  when the camera is not recording and not in 4K Photo, otherwise the camera's own answer. This is the G80 twin of
  upstream PR #18 (GX85).
- **While recording:** the movie display ratio at 0x13d162 changes from {16,9} to {4,3}. The LCD frame is fitted to that
  ratio (720x404 becomes 640x480), and the record format stays 0x315.

Dead ends, all tested on the camera:

| Change | Result |
|---|---|
| Format 0x123 during movie recording (plain patch, or record start reusing the standby format) | the picture froze, battery pull |
| LCD layer display size 640x480 through set_layer | no scaling: the image was drawn 1:1 with garbage rows |
| Format 0x30d -> 0x11a at 0x1ef726 | no effect |

The LCD buffer size comes from the display-ratio fit in 0x18d8de -> 0x26f7be.

Live view tag: two lines at the top centre, for example `OPEN GATE 4:3 · 24p · crop 1.11` over
`4128×3096 › 3328×2496 · oversampled`, amber when paused. Its sprite borrows the menu's band buffer (no BSS room left on
the G80), and it uses the chip's free-spot placement. The Barlow font has no '→' glyph: use '›'.

### Picture shape on LCD / HDMI / EVF (19 Dec 2026, tested on the camera, build isod2)

Round lens cap in frame, HDMI through an Elgato capture.

| Mode | HDMI standby | HDMI recording | LCD standby + recording | EVF |
|---|---|---|---|---|
| 4:3 Crop 24p | 4:3 pillarbox, round | same | 4:3, round | 4:3, HUD wrong (below) |
| 4:3 Full Sensor 30p | 4:3, round, but the **crop view** (about 1.11x tighter) | full sensor | full sensor, same view in both | not checked |
| 3:2 Crop 30p | correct | correct | correct | not checked |
| Off 30p | correct | correct | correct | not checked |

Open:
- ~~EVF: NOVA HUD drawn in LCD coordinates~~ FIXED 19 Dec (evf2, user-verified): the EVF shows the whole 1024x768
  OSD surface, the LCD its top-left 720x480. The menu (g_present_evf) and every HUD read/write (hud.c EX/EY/PX,
  ev_get/ev_put) are scaled x 64/45, y 8/5 while S2+0x24 is set; hud_image_rect maps the EVF picture back to LCD
  pixels. Small offsets remain (the 100Hz label next to the shutter value): accepted.
- **Full Sensor standby shows the crop view after a cold boot** (LCD and HDMI); at record start it widens to the full
  sensor, and a Rec Quality round trip (4K 30p -> 25p -> 30p) fixes standby too. Cause: NOVA applies the set after the
  camera has started live view, and the camera rebuilds the sensor mode only on a Rec Quality change. Only with HDMI
  connected at cold boot: a boot without HDMI is correct, and HDMI plugged in later keeps the full view.
  Tried 19 Dec (opengate.c OG_RELATCH / OG_DIAG, both off): the cached LV format 0x1d9dc7a reads 0x315 in every case
  (not the cause); calling the Rec Quality setter 0x334ad8 + change request 0x1f694a(1) / 0x1f66ec(1) on the UI task
  does rebuild live view (25p came up wide), but the step back to 4K 30p stays cropped, also with the 30p set applied
  before the switch (ogr5). PARKED 19 Dec (user). Workaround: boot without HDMI, or switch Rec Quality away and back
  by hand. A fix must not delay live view at boot.

### NOVA's HUD with an HDMI monitor (issue #12, 31 Dec 2026; stage 2 camera-tested 1 Jan 2027, rc3 round)

**Camera test 1 Jan 2027 (HUD_TV_LCD 1, HUD_TV 0, HDMI_DIAG 1; Elgato HD60S, HDMI Info Display on):** NOVA boots, the
camera's own icons are in the HDMI picture, NOVA's elements show neither on the monitor nor on HDMI. HDMIDIAG.TXT
(power-on record): TV screen id 8, TV surface 1920x1080, stride 7680, buffers 0x166f7d00 / 0x15f0ed00, index 1, words
0xRRGGBBAA (0x6c6c6cff at 1680,4); LCD surface unchanged (1024x768, 0x1594ed00 / 0x1564ed00); both surfaces swap
(begin 23 / 23, present 23 / 23, resync 5 / 5); the HUD was not hidden (reason 0) and composed 47 LCD frames.
Cause, read from the firmware: with a TV screen the camera draws its GUI once, into the TV surface. The draw target
(0x3c0541c, setter pb1 0x943864) has one caller, pb1 0x9b2f1c, which sets it to 1 while 0x9fc36c ("TV layout":
byte 0x3c65552 == 1 and byte 0x3c65551 == 0) holds; every draw primitive makes that one screen current
(0x9438a2 -> 0x943fe2). Frame begin (0x942fce) and present (0x943394) still swap both surfaces, so the funnel counts
LCD swaps and NOVA composes into LCD buffers nobody draws. Inferred from the test, not read: the monitor does not show
the LCD surface in this state (NOVA's pixels were in it). So stage 1 cannot work, and `HUD_TV` is now 1: the elements
go into the TV surface.

Open after this test: what the monitor shows with Info Display on (the HDMI layout scaled down, or the picture without
icons), and whether NOVA's own menu (it draws into the LCD surface) is visible there. The HDMI_DIAG record now has the
plane masks (line s), the GUI's draw target (line g word 11), the LCD screen entry (L), all HUD counters (h) and a
sample of the shown LCD buffer (q).

Report: with an external monitor NOVA's on-screen items are gone unless HDMI Info Display is off. Cause in the code:
hud.c hid every element while the GUI's TV screen id (`TVSCREEN`, G80 0x3c05400) was not -1. Nothing on the recording
side checks HDMI. Inferred, not measured: Info Display on = the GUI opens a TV screen (id set, second surface), off = no
TV screen. Three compile switches in hud.h (G80 only):

| Switch | Default | What |
|---|---|---|
| `HUD_TV_LCD` | 1 | The elements stay on the camera monitor while the TV screen exists (the `TVSCREEN` test is gone in `hidden_reason_now` / `pb_reason_k`). The funnel already composes only into the LCD surface. If the LCD surface record no longer holds the two LCD buffers, the HUD hides itself (`HUD_HIDE_NOSURF`). |
| `HUD_TV` | 1 (since 1 Jan 2027) | Draws into the TV raster (`hud_tv_swap`, called by disp.c at every real swap of the TV surface). Chip (messages, EV/ISO readout), tag column and recording frame; LCD layout stretched over the raster (x * W / 720, y * H / 480). Only in the swap hook; a rect is drawn where the raster is empty and erased only while its hash still matches; each TV buffer has its own bookkeeping; at the frame-begin swap the standby buffer gets the elements too and its stale pixels block nothing. NOVA's task never writes the TV: after it changed the camera monitor between two frames it asks for one repaint (FW_REDRAW, at most one a second, while `TVSCREEN` != -1). Accepts a surface only if 720..1920 x 480..1080, stride = W * 4, buffer handle 0x15000000..0x18000000. Not on the TV: frame guides, darkening, dimmed ISO, ISO/EV tag, own placement. Bookkeeping in `.g80hi` (768 B). |
| `HDMI_DIAG` | 0 | Test builds: `a:\HDMIDIAG.TXT`, one record 3 s after each HDMI state change (legend in disp.c above `hd_tick`). |

Size 1 Jan 2027 (3cb5b05 + this change, payload end, limit 0x910000): default build 0x90e9b4 (`HUD_TV` 1), with
`HDMI_DIAG` 1 0x90edb4; `.g80hi` ends at 0xd1f2a0 / 0xd1fea0 (limit 0xd1fff8; the diag buffer is 3072 B, 2 records).
Older numbers: size (release payload `_end`, limit 0x910000, measured on eea0a25 where the release build ends at 0x90fdb4):
`HUD_TV_LCD` alone 0x90fdb4; with `HUD_TV` 1 0x90ffb4 (880 B of code, 16 B before the next 0x200
step, which would pass the limit); with `HDMI_DIAG` 1 0x90ffb4 (872 B). `HUD_TV` and `HDMI_DIAG` together do not fit.
`_end` moves in 0x200 steps (a 512-byte-aligned BSS object after `.data`).

Answered by the 1 Jan record: surface record, word format, begin / present swaps (see above). Listed before it came back: the G80's TV surface record (size, stride, buffer addresses, index rule), the
word format of the TV buffers, whether the TV surface swaps as begin / present like the LCD, whether the camera's TV
layout leaves the stretched LCD spots free, whether the LCD keeps its 720x480 layout with Info Display on.

## Frame guides on the G80 (18–19 Dec 2026, tested on the camera)

- With Open gate active the guides follow the 4:3 picture (40,0..680,480). New option "16:9 + 9:16" (G80 only): solid
  16:9 lines, dashed 9:16 lines (12 px dash / 12 px gap) over the full picture height.
- **Drawn "under" the icons, inside the UI plane.** Guide pixels go only where the OSD is empty (alpha < 16) or already
  holds a guide pixel; camera icons and NOVA readouts stay on top, cut to their own pixels. Guide pixels carry their own
  colour code (`HUD_UNDER_MARK`), so removing them never touches a camera pixel, and other NOVA elements treat them as
  empty. They are added to each finished frame in the swap hook; the frame on screen is written only after 150 ms
  without a swap. Writing it every tick (under1) fought the camera's redraws: flicker, ISO numerals covered.
- DISP: in the camera's "no info" views (0, 10, 11, and the G80-only 14 = no info + histogram) NOVA hides its
  information (chip, Open gate tag, ISO/EV tag, 100Hz label); guides, darkening, safe area and recording frame stay.
  Seen on the G80: 3 = info + histogram, 13 = info + level gauge + histogram (same values as the GX80).
- **A real layer between live view and UI: not usable.** The display block has video planes PIC1/PIC2 and graphics
  planes A, B, C, D (= UI, id 6), E (id 7, the UI on HDMI) and F (id 8). F is never sourced or enabled by the firmware.
  Test (pf1–pf4): plane F set up through `0x1984be` with the plane-E struct (bus address needs bit 0x10000000, like the
  UI plane's `0x1564ed00`), enabled through v[9] in the visibility hook. Registers read back correct (shadow block
  0x1db3c78 + 0x1e0..0x20c), but the strip never showed as a layer, also with the live picture off. Its colours only
  appeared inside NOVA's opaque white EV/ISO numerals, away from its position (red/yellow flashes). Dead end; test code
  removed. Planes A–C are above the UI (A = histogram/level gauge).

### Native-pass guides and darkening (19 Dec 2026, tested on the camera)

NOVA's frame guides and the darkening outside them are now drawn by the camera's own GUI pass, behind its icons:

- Hooks in postboot1 (base 0x920000):
  - The Guide Line dispatcher at 0x9f896e (entry `fe b5 04 46`, continue at 0x9f8972).
  - The clipped single-icon redraw call at 0xa2cfd0 (`bl 0xa2cdbc`, bytes `ff f7 f4 fe`).
- fill_rect at 0x9fb9f8 takes (y0, y1, x0, x1, palette index, mode 0).
  - Units are 360x240: 1 unit = 2 LCD px, ends exclusive.
- GUI palette at 0x3dec718: 512 RGBA words, premultiplied. Slots 0x10b..0x1ff are zero.
  - NOVA uses 0x1f0 for the lines and 0x1f1 for the darkening.
- Opaque colours are written exactly. A see-through colour loses its low channel bits: 0x00010066 came out as 0x00000066.
  - So the darkening's mark is plain black with the level's alpha.
- NOVA's readouts treat these mark pixels as free:
  - They blend their soft edges onto them and restore them when they move.
  - A readout the camera partly repainted with the band counts as still NOVA's (`only_ours`).
  - The dim of the camera's own EV/ISO digits leaves mark pixels alone.
- Black darkening is not offered on the G80: the NOVA readouts kept flickering on it. 20–80 % are steady.
- A new guide shape, darkening level or colour needs a full repaint. NOVA queues FW_REDRAW (0x1f67fc, UI task) once the
  NOVA menu is closed. Tested: shows at once, nothing else blinks.
  - The LV full repaint itself is pb1 0x9e7e26, reached from the GUI state handler 0xa0ebd8 (case 4).

## Focus readout and AF logger (1 Jan 2027, NOT camera-tested)

**Focus readout** (default build). Row *Focus readout* Off / On (default Off) in the Focus page, after *AF speed (video)*.
NOVA.CFG key `focus_readout`. Needs the on-screen tags (HUD) on.

- The AF row of the tag column shows a bar: infinity at the mountain on the left, closest focus on the right (2 Jan 2027: mirrored, camera-verified the
  same way round as the camera's MF guide), a marker at the lens position. With AF Far acting the word Far follows the bar.
- While AF searches the AF tag and the marker are amber, held 0.6 s. Searching = AF sequence state M+0 (0x1d8fb4c) == 3,
  or an AF request (G+0x628 / 0x62c) while the lens travels more than 0.4 % of its range in a tick. The first build
  used G+0x660 == 4 or S+0x6fc == 1: wrong (round 1 below). The new rule is not camera-tested.
- Read only, NOVA's task: true lens position G+0x4e6 (0x20bb0a2), lens limits S+0x0c (infinity) / S+0x0e (closest).
  No row when the limits are missing (no lens, or a lens without contacts).
- The position is quantised to 48 steps with 3/4 step hysteresis. The video AF wobble (6 to 14 lens units of about 980)
  does not redraw the column. Nothing in the recorded file changes.
- The AF row is the first row the column drops when its sprite is full (340 x 96 px).
- HDMI: the bar is part of the tag column, which HUD_TV draws into the HDMI screen.
- Open: that S+0x0c / S+0x0e are valid in every focus mode and with every lens; that the two search flags also show an
  AFS half-press scan; which side a user expects for "near".

**AF logger** (test builds only, `XCF="-DAF_LOG=1"`, `src/aflog.c`). First step of the "AF steadiness" idea and the
measuring tool for AF Near. Replaces the USB sampler, which hangs the link.

- The Rack focus lens hook (0x275416, lens task, every frame) is always installed in these builds and calls `afl_frame`.
- Frames are logged while recording, while AF searches and 0.5 s after, and while the lens moves outside the video
  monitor phase. Other frames are counted.
- The buffer is 28 KB (`.g80afl`, after .bss). NOVA's task writes it as text to `a:\AFLOGnn.TXT` (first free number)
  when the camera is not recording and 1.5 s passed without a record, or the buffer is 3/4 full. At most one write a
  second. Nothing is written while recording, so one clip must fit the buffer: about 25 s at 60 AF frames a second. A
  full buffer stops logging until the next write and a message says so.
- A message names each file that was saved.
- Lines: `K` constants (0x4ea60..0x4eb1f with the twin blocks A 0x4eaa0 / B 0x4eae0, 0x50a60..0x50b9f with the lever
  and the speed table 0x50aa0, DFD gate 0x54c02); `t` absolute ms; `f dt pos step phase drive req rec` one lens-task
  frame; `c name value` a watched field changed; `g frames ms` frames not logged; `! search start / stop dfd n min max
  S+0x754 pos target`; `p peak:state` of the 49 grid areas at search stop.
- Watched fields: M+0 / +1 / +0x1e / +0x20, W+4 / +8 / +0xc / +0x10..+0x16 / +0x1c..+0x26 / +0x70 / +0x72, the flags
  0x1dfd20c.., S+0x4a target, S+0x211 rule, S+0x6fc, S+0x212, AF frame rate S+0x6d4 (0x1df5f14), limits S+0x0c / S+0x0e,
  wobble period G+0x3f2, G+0x3f0, G+0x43c, G+0x192, scene metric G+0x265, 0x20bd5e6 / 588 / 58a, focus mode byte.
- What the first log answers: block A or B in video (W+0x14 = 18 means B); AF frame rate against the file frame rate in
  FHD 24p / 30p (`affps`, `per` and the `dt` of the frames); whether the DFD map is filled during video (`dfd n`).

### AF log round 1 (1 Jan 2027, build afr2log, owner's camera; lens with limits 0 / 5674)

Files AFLOG00..05 and clips P1090710 (FHD 25p) / P1090711 (FHD 30p), kept outside the repo. [data] = read from the logs.

- **The bar shows** (owner). Clip frames against the log: position about 800 = far cabinet sharp, about 3480 = near
  bottle sharp. Larger = nearer on this lens too, so the bar's direction is right. [data]
- **No amber seen: the search flags were wrong.** G+0x660 read 4 in every frame of the AFS-mode logs (00, 01, 04, 05),
  monitor and search alike. In AFC mode (03) it read 5, and 4 only while half-pressed. S+0x6fc stays 1 for seconds after a
  scan. [data] The marker was therefore amber all the time or never (the upper bytes of G+0x660 were not logged).
- **AF sequence state M+0** [data]: 1 = monitor (wobble, drive state 3), 3 = search (hill climb), 4 = in focus / fine
  approach (lens still or creeping), 0 = restart, 6 = idle. This is the search flag now.
- **Twin block: B.** W+0x14 = 18, W+0x10 = 5, W+0x16 = 24 at 60 AF frames (20 at 50), M+0 = 1 in monitor. These are
  0x4eae0, 0x4eae2 and 0x4eae8 of block B. [data]
- **AF frame rate is twice the file rate in FHD.** FHD 25p: 1290 lens-task frames in 25.8 s = 50 a second. FHD 30p: 1061
  in 17.7 s = 60 a second. The field 0x1df5f14 reads 60 in both (240 / 120 during an AFS half-press scan). [data] That
  the sensor is read at 50 / 60 and every second frame is left out of the file is likely, not proven.
- **Wobble.** One lens move every 4 AF frames (M+1 runs 6, 7, 7, 8), so one move per 2 file frames. Step 15 to 18 units
  at the far end, 20 to 45 near the close end (0.3 to 0.8 % of 5674). The move period G+0x3f2 is 2133 at 60 AF frames
  and 2560 at 50: half an AF frame. The moves do not alternate: the lens walks 5 to 10 steps one way, then back, about
  100 units peak to peak in about a second. A static scene alternates about 2 s of this with 1.3 to 2 s of standing
  still (M+0 = 4). [data]
- **Search.** All 4 searches in the two clips started when the low-contrast count W+0x26 reached W+0x16 (0x4eae8, 24 at
  60 AF frames), not through W+0x22 against 18. The climb moves 16 to 24 units per AF frame (about 1000 to 1400 a
  second), takes 1.7 to 2.4 s over about 2600 units and overshoots by 100 to 200. Then M+0 = 4: one move back
  to the peak and a hold of 2 to 4.4 s. [data]
- **AFS half-press scan.** 240 AF frames a second, 0.4 to 0.9 s, lens from 830 to 807, visiting only 234 to 1728 of a 0..5674 range: a
  partial scan again. [data]
- **DFD map during video: not answered.** The logger took its DFD summary at search flag changes, and the flag was
  stuck. The one summary taken (standby, first search after power-on) shows 57 areas with a DFD value, positions 736
  to 872. The 11 summaries of logs 02 and 03 (standby, AFC and MF) show 0. [data] The afr3log build samples at M+0 changes.
- Next: the owner names the lens. Then a test row in the AF_LOG build for the block B values (step 0x4eaea / 0x4eaec /
  0x4eafe, low-contrast limit 0x4eae8), measured with the logger.

### AF test build aft1log (1 Jan 2027, AF_LOG only, NOT camera-tested)

The default build is byte-identical to the build without these changes (checked by sha256).

- **Correction to round 1:** after a search, M+0 = 4 is one short move back to the peak and then a hold of 2 to 4.4 s
  with the lens still. There is no slow fine approach. What ends a hold is not in the round 1 logs: the scene bucket
  M+0x20 was below its limit at 2 of the hold ends and flat at others. The test build logs M+2..M+0x2e during holds.
- **Row *AF steadiness (test)*** (Focus page): Stock / Smaller steps / Search later / Both. Block B, plain RAM, guarded
  (0x4eae0 = 18, 0x4eae4 = 12288, each value stock or test value). Smaller steps: 0x4eaea 128 -> 64, 0x4eaec 256 -> 128,
  0x4eafe 256 -> 128. Search later: 0x4eae8 24 -> 48. Not saved in NOVA.CFG. Stock at power-on; the power-off screen
  writes stock back. `src/aflog.c afs_*`.
- **NOVA Fn *AF Near (test)*** (function 39): lever 0x50a60 = 0x0600 (rule 1) through the AF Far code. Hold, double tap
  locks, touch Fn toggles. The AF row says Near.
- **Logger:** file header `AFLOG 2 steadiness <n>`; new fields `lever`, `Bstep` (0x4eaec), `Blow` (0x4eae8), `s6ac`,
  `g67c`, `s718`, `s71a`, and `M02`..`M2e` (only while M+0 is 4 or 0). Buffer 26 KB.
- Test texts are in `src/aflog.h` / `aflog.c`, outside the translation list.
- **aft1log did not come up on the camera (1 Jan):** LED as at a normal start, no NOVA on screen, camera works as stock.
  Cause not proven. Emulator, test flavour: the start-up reaches stage 4 and then 5 (ready), with the same hook state
  and breadcrumbs as the default build of e0861e1 run the same way. The release flavour cannot run in the emulator.
  Not ruled out: the crash-loop breaker skipping one start (NOVA.RUN), the release layout (.bss ended at
  0x9107b4; the AF_LOG build that booted ended at 0x9101b4), a fault the emulator does not reach. Build aft2a: same
  features, `spr_rec` moved to `.g80afl`, .bss ends at 0x90fdb4. Build aft2b: e0861e1 with AF_LOG only (.bss 0x9101b4).
- 1 Jan, card evidence (clips_20261231/aft1_noboot, aft2a_noboot): aft2a shows the same fault, so the layout is not the
  cause. NOVA's task runs in both builds: each start wrote AFLOGnn.TXT about 6.3 s after power-on, later ones up to
  14.7 s, and aft2a wrote NOVA.RUN = ready. Suspected cause (not proven on the camera): the logger searched the first free
  file number by reading every AFLOGnn.TXT in one tick. The card held 15 files when aft1log first ran (24 now). While
  that search runs NOVA's task does not answer; after 150 key scans the key-task watchdog (fw.c key_after) calls
  hud_suspend(1), and only the start-up clears that flag. The HUD and the menu then stay hidden until the next start,
  which repeats it. The earlier logger builds ran with 0..14 files. The emulator's file calls take no time, so it
  cannot show this. Build aft3: one file per tick in the number search, hud_suspend(0) after each log write, no log
  record for the first lens-task call after the start. General weakness, open: any stall of NOVA's task longer than
  the watchdog hides the HUD for the rest of the session, in every build.
- 2 Jan, rounds rc7log 1 and 2 (clips_20261231/rc7log_round, rc7log_round2): none of the AF steadiness settings is
  visibly calmer than Stock on a still scene (sharpness variation under about 1 % in all four) and Smaller steps had a
  failed search and an 8 s return in the pans. Not shipped. Every request-driven video search is the same in all
  settings: 0.45 s wait, one step back of about 112, run in three stages (16 / 64 / 112 units per 60 Hz lens frame), the
  peak position appears about 6 frames after the lens passed it, overshoot 420..800 units. AF Far: farthest object 3 of
  3. AF Near (lever 0x0600): the scan reaches the closest end, the pick was nearer in 5 of 8, farther in 2.
- 2 Jan, last AF test build (AF_LOG only, aflog.c / aflog.h; NOT camera-tested): row AF speed cycle (test) steps the
  video AF speed table Stock -> Slow -> Slowest after each search (af_vs and NOVA.CFG untouched, own value back at Off
  and at power-off). Logger version 3: frames are written only when something changed or 200 ms passed; `k area max
  centre` = per-area value R+6 during a search (largest of the 49 areas and the centre area; whether R+6 is the live
  contrast is not proven); M+2..M+0x2e also during searches; new watched values vtab2 (0x50aa4: 48 Stock, 24 Slow, 12
  Slowest), B0a, B1e (rest of the steadiness values), rq628..rq62e (the two AF request words), half (shutter half-press
  from NOVA's key word); `! search start` ends with `speed <vtab2>`. s6ac and afpos left the watch list.
- 2 Jan, AF Near desk study: the `p` values (R+6) are each area's peak LENS POSITION, not a contrast value. Under
  lever 0x0600 the lens jumps to the near end and scans down; the target is set once, after the scan. In 3 of the 8
  Near searches of rc7log round 1 the camera chose a farther subject although 13..14 areas with state 1 held a nearer
  peak (AFLOG09 twice, AFLOG11 t248368). Picker 0x27fb32 (writes S+0x44), callers `bl` at 0x280102 and 0x28025e.
- 2 Jan, AF Near pick test build (AF_LOG only, aflog.c / aflog.h, one call in feat_boot_apply; NOT camera-tested): row
  AF Near pick (test) Off / Log only / On rewrites both `bl 0x27fb32` to `bl afp_pick` (original bytes ff f7 16 fd and
  ff f7 68 fc checked; restored at Off, at the power-off screen, stale branch restored at the start). While the lever
  is 0x0600: candidates of L = 0x1dfd2a0 with state 1 and a peak, sorted nearest first, groups split at gaps over 100
  units, nearest group of 2 or more wins, highest stock score inside; On writes that area to S+0x44 unless the stock
  area is in the group. Log line `P stock a nova a mode m calls c n n | idx:pos:state:score:v164:v168 ...` (R+0x164 /
  R+0x168: meaning not proven). Row AF Near score gate (test) writes 0x50b8e 768 -> 0. The AF speed cycle row is
  removed (answered: rc8log, slower table = less overshoot). Log buffer 0x6000. Logger header AFLOG 4.
- 1 Jan, AF Near pick camera-tested in the test build (rc9log, photo AFS 49-Area, 25 mm f/1.7; AFLOG32.TXT): 27 picks
  with mode 2, NOVA replaced stock area 71 by grid area 22 eleven times, no AF fault, the picker is called at both
  sites in each search; owner: the hand was sharp on about 99 % of the presses.
- 1 Jan, **AF Near in the default build** (roadmap item 3; default build NOT camera-tested): NOVA Fn function 39
  "AF Near" in every G80 build (G9P_FN_AFNEAR 0x7fc, G9_FNF_MAX 39), handled like AF Far (hold, double tap locks,
  touch Fn tap toggles, Near goes before Far, AF tag "Near"). feat.c: afn_key / aff_tick write the lever 0x0600, and
  the pick (afp_pick, moved from aflog.c, same rule as the test build) is always on while AF Near acts.
  **Hook only while acting**: aff_tick installs both `bl afp_pick` before it writes the lever and restores the
  original bytes in the tick after the lever is back at 0x0200 / 0x0a00. Chosen over "while assigned" because the
  camera's AF code then stays stock in AFC, video and every press without AF Near, and afp_pick does nothing once the
  lever has left 0x0600, so no wait for the end of the AF cycle is needed. Cost: two code patches per press and per
  release. Each site is at an address with bit 1 set, so p_code_patch writes it as two halfword stores (as the Rack
  focus hook site 0x275416); a core that executes the site between the two stores would branch wrong. Not seen in the
  test build (row changes) or with Rack focus. Byte check before the patch: a difference gives the toast
  "AF Near: AF code differs" and AF Near stays off until the next start. Stale branch restored at the start
  (afp_unstale in feat_boot_apply, all G80 builds); the power-off screen calls aff_off (stock lever, original calls);
  both sites are in the unhook journal (one entry each, reused).
  Help: an Fn row whose function is AF Near shows the AF Near help text (g9menu.c fnk_help, English only).
  New texts without translation: "AF Near", "Near", "AF Near locked", "AF Near unlocked", "AF Near: AF code differs",
  the help text. lang/en.txt not regenerated (translations come before the release).
  AF test build: rows and P log line unchanged; row AF Near pick (test) now starts at On; Off = lever only, no hook;
  log buffer 0x5c00 (test flavour payload end 0x918d40, limit 0x919000).
  Size (compile check in a throwaway tree, not a card build): default payload 477924 -> 479388 bytes (+1464), payload
  end 0x90f5b4 -> 0x90f9b4, limit 0x910000 (1612 bytes left). RAM: about 40 bytes of .bss.
  Not tested: the default build on the camera, patching at press / release, AFC, video, 1-Area, face / tracking, other lenses.
- 1 Jan, **AF step (roadmap #7) PARKED by the owner** after the rc14log round: preselect works on the camera (tap AF Far without half-press -> white square -> the next half-press focuses there, green box on the square); full scan on AF Near gives the whole subject list; the squares sit on the right cells (AF area order = spiral from the centre, decoded from record words +0x15c / +0x160). Not reachable: a tap while the shutter is half-pressed (the firmware drops new Fn presses before NOVA's key hook). The pan words 0x1dae356 / 0x1dae358 do not react to panning. Cost in the default build about 3 KB against 1.1 KB free, for a rarely used gesture: parked. All code stays in the AF_LOG test build (aflog.c); AF Near / AF Far stay in the default build.
- 1 Jan, **AF step + step preview test build** (roadmap #7; AF_LOG only, aflog.c / aflog.h, hooks in feat.c / ovl.c;
  NOT camera-tested). Step: with the shutter half-pressed and the AFS cycle done (G+0x62c == 2) a press of AF Near /
  AF Far starts a new cycle as AF Near. Row AF step trigger (test) Off / 62c / 628 + 62c / 62c + state picks how
  (G+0x62c = 1; also G+0x628 = 1; also the sequence bytes 0x1d8fbf0 / +1 zeroed). Row AF step full scan (test): weight
  gate 0x50ada 256 -> 0x7fff during the cycle. First pick of a cycle: groups (gap = lens span / 28, at least 100; two or
  more areas, score sum above 0; up to 8, nearest first); current = group closest to the lens position at the press,
  target = next nearer / farther; fine-pass picks take the group or area within 300 units of the target. Toasts
  "Nearest subject" / "Farthest subject" at the end of the list, "AF step: no new scan" when no pick came.
  Preselect: one short press without half-press (350 ms wait) marks the previewed square white, AF Near stays set, the
  next half-press picks the group closest to that square's lens position; the same button again cancels.
  Preview (row Step preview Both / Last direction / Off, variable step_preview, not in NOVA.CFG yet): after a pass with
  the picker hooked (AF Near, a step, and in this build AF Far: list only, pick unchanged) a square of 4 solid HUD
  elements (8 in all, info = 1, no force) on the best-score area of the next nearer and next farther group. Both: the
  nearer square has a thick bottom bar, the farther one a thick top bar (no N / F letters: they need sprite memory).
  Grey after 3 s or when a pan word (0x1dae356 / 0x1dae358, s16) moves 1024 from its value at the pass (AFPV_PAN, a
  guess); gone after 10 s, at the next pass, in a menu, on a photo / movie change. Grid (aflog.c AFG_*, per mille of the
  image rect): x0 80, y0 100, width 840, height 800, box 91 % of the pitch; area -> column = area % 7, row = area / 7 is
  ASSUMED (the RAM dump was not in 49-Area mode; rc9 areas do not prove it).
  Log AFLOG 6: P line + site / lens / sdir / ng / cur / tgt / G groups; R line per step end; Q 1 line per square change
  (areas, drawn x / 4 and y / 4), Q 6 every 0.5 s with the raw pan words; T line for the tag column.
  Row AF Near score gate (test) removed (.data slot full). Log buffer 0x4400. Sizes (throwaway tree): AF_LOG release
  payload end 0x917140, test flavour 0x918940 (limit 0x919000).
- 1 Jan, tag column, AF row without "Far" / "Near" text (owner, default build rc10): cause NOT proven. The drawer and
  the row assembly give the text in the host simulator; mkg80 rewrites nothing in that code. Suspect: the camera font
  had not delivered the letters when the column was drawn, and the column (unlike the chip) was not drawn again.
  Fix in every G80 build (ovl.c): d_col records nf_missed, and the column is drawn again when natfont_gen() changes.
  Default payload 479468 bytes, end 0x90fbb4 (1100 bytes left). The AF test build logs a T line when the AF row's text
  appears or goes, with the blank-letter flag.
- 1 Jan, rc11log camera round (332e9b8; AFLOG33-47, owner video): both step rows were Off (header trig 0 full 0), so no
  step ran and there is no R line. Tag text: "Near" / "Far" show next to the bar in the video; T lines give the text
  with blank = 0 every time and the late-letter redraw never ran (no T 255 line), so the rc10 cause stays unexplained.
  Preview: squares came in 4 of about 9 AF Far passes, always on area 2, drawn in the top row at x 248 y 48 while the
  nearer subject (two cups) was in the centre and below: the area -> cell rule was wrong. None after AF Near: its list
  had one group (the scan does not reach the far subject, and the nearest subject sat in areas 40..42, score 0, which
  the score rule dropped). None in the other AF Far passes: the camera's pick was index 50 / 51 / 54 (above 48, no
  record), so the current group was unknown. Areas 25..48 had score 0 in every P line, areas 0..24 never.
  Pan words at rest: 4..8 and 32..43, at most 7 from the value at the pass; no pan in the round, grey came from the 3 s rule.
  AF Near picked area 42 (score 0 group at 2300..2380) in 5 passes; the lens ended at about 2390.
- 1 Jan, test build changes after rc11log (AF_LOG only, NOT camera-tested): rows start at 62c and full scan On; current
  group = group at the lens position when the cycle is done; groups need two or more areas (score rule dropped); the
  list keeps groups of earlier passes unless a pick's candidates span their position, and a step to a group that the
  scan did not reach gives "AF step: no subject found"; AFPV_PAN 24; area -> cell ASSUMED 0..24 = inner 5x5 row by row,
  25..48 = outer ring clockwise from top left; log AFLOG 7 with an A line (record words +0x158 / +0x15c / +0x160 of
  all 49 areas) to settle the mapping. AF_LOG test flavour payload end 0x918b40.
- 1 Jan, rc12log camera round (7f3a1e8; AFLOG48-53, owner video): no step ran. At every AF Near / AF Far press the
  half-press was already gone: `half` and the camera's own request word rq628 fall to 0 in the same 0.1 s as the
  release of AF Far (lever back to 512), in all 6 passes. The taps then acted as hold / double tap ("AF Near locked"
  in the video). No preselect either: after the AF Far passes only a farther square existed and AF Near was tapped.
  **Area order settled** (A line, the same in all 6 files): record word +0x15c low half = cell number, +0x160 = row;
  0 centre, 1 left, 2 right, 3 above, 4 below, 5..8 inner corners, 9..24 the 5x5 ring clockwise from its top left,
  25..47 the outer ring clockwise from row 0 column 1, 48 top left corner. The squares of this round (area 0 at
  x 172 y 104, area 1 at x 248 y 104) were therefore in the wrong cell. Video: with the half-press held only the
  bottom and right bar of a square showed; the whole square after release; grey after 3 s. Tag text Near / Far shows.
  Pan words: 4..8 and 34..37 in all 36 Q 6 lines, peak 5 at most: no pan while squares were on, scale still unknown.
- 1 Jan, test build changes after rc12log (AF_LOG only, NOT camera-tested): area -> cell table from the A line; the 8
  bars have force = 1; Q 6 lines every 0.5 s with or without squares.
- 1 Jan, rc13log camera round (93b5bfd; AFLOG54-58, owner video): no step ran. In three windows the half-press was
  held 1.0 to 2.7 s after the cycle was done (half 1, rq628 2, rq62c 2; AFLOG55, 57, 58) and the owner tapped AF Near
  (Fn11) in one of them: the lever stayed 512 and no R line came. A press that reaches NOVA (fnk_key -> afn_key) changes
  the lever either way (step: AF Near for the cycle; no step: the normal hold), so the press did not reach NOVA's key
  hook, or the hook's raw mask did not carry the Fn11 bit (0x8000) while half-press was down. Cause not found.
  Area table confirmed in the video: the camera's green box (pick 1 = left of centre) sits directly left of the amber
  square on area 0 (centre), same size, same row. Whole squares with force = 1, also with the half-press held.
  Preselect not exercised: after the AF Near pass the list had one group (the near scan does not reach the far subject).
  Pan words: rest 4..6 / 33..38, one sample during the pan 30 / 10.
- 1 Jan, test build changes after rc13log (AF_LOG only, NOT camera-tested): Y line (raw key mask of the key hook, keys
  seen since the last Y, NOVA-owned buttons) and Z line (camera key state words 0..2) on every change; the whole range
  is scanned whenever AF Near acts and the full scan row is On (gate 0x50ada = 0x7fff while the lever is 0x0600); a
  square goes on the group's best area whose record does not now show the current subject (second / third best kept);
  AFPV_PAN 12; log buffer 0x4000 (test flavour payload end 0x918b40).
- 1 Jan, rc14log camera round (ab8fb86; AFLOG59-67, owner video, camera on a tripod):
  **Preselect works** (AFLOG61, the one R line `R 1 1 5 2 0 0 0 4 2 1 83 1`: done, farther + preselected, 4 picks,
  1.3 s): AF Near had focused the can (lens 2539), the amber square was on the cup (area 1); one tap on AF Far (Fn1)
  turned it white; the next half-press ran a full scan (P site 2, lens 5674, 29 candidates), picked area 1 and the
  lens ended at 2242. Video: the green box lands where the white square was, the cup is sharp.
  **Full scan on AF Near works**: gate 32767 while the lever is 1536, picks at site 2 only, three groups in the list
  (about 2550 can, 2220 cup, 765 cabinet), farther square after every AF Near pass. AF Near picks the can (areas
  41..46, outer ring, score 0).
  **No Fn press during a held half-press reaches the key hook**: in 7 windows with the half-press held after the cycle
  (AFLOG65, 67) the Y line (raw mask at the top of key_after) never gains an Fn bit (Fn11 0x8000, Fn1 0x80000); a
  press before the half-press shows (Y 00008001 / 00080001) and a release during it shows too. The Z words never carry
  NOVA's buttons (the hook hides them). The 62c trigger is therefore still untested.
  Pan words: 97 samples, largest deviation 7, no grey by pan, although the owner panned on the tripod: the words
  0x1dae356 / 0x1dae358 are not a usable pan signal so far.
  Size of the step / preview code in the test build (nova.sym): about 4.1 KB of code, 0.25 KB of data.
- 1 Jan, test build change after rc14log (AF_LOG only): W line = a changed camera key state word 3..11 (index, value,
  previous value), to see which controls (dials, other buttons) pass while the half-press is held.
- 2 Jan, roadmap #6 AF stickiness (less hunting / pulsing of video continuous AF), desk study + AF_LOG test build.
  NOT camera-tested. [disassembly, partial] Video monitor 0x169bca..0x169fce (W = 0x1dfd218): W+0x26 counts AF frames
  while the contrast stays under the level kept at the last lock (0x169dac..0x169dd0; reference = area record +0x16
  copied to +0x60 at 0x16a3ac), a search starts when W+0x26 > W+0x16 (0x169f48). Loader 0x166466 / 0x166580:
  W+0x16 = word * AF frame rate / 60, word = 0x4eae8 (24 = 0.4 s) or 0x4eb04 (60 = 1 s) when the mode word 0x1dfd190
  is 0x2004 (logged so far: 1, 0x2001, 0x8001; which AF mode gives 0x2004 is not known). Second path: W+0x22 >= W+0x14
  (0x4eae0 = 18) = directed move; third: W+0x20 >= W+0x10 (0x4eae2 low byte 5). The camera has [AF Sensitivity] in the
  Custom menu (manual P211, AFF / AFC; minus side waits before refocusing); its RAM place and its effect on video AF are
  not known. Test build: rows "AF hold (test)" Stock / 1 s / 2 s (0x4eae8 = 24 / 60 / 120, 0x4eb04 = 60 / 60 / 120) and
  "AF steadiness (test)" Stock / Smaller steps (0x4eaea 64, 0x4eaec 128, 0x4eafe 128); "Search later" dropped (AF hold
  owns 0x4eae8). The three #7 test rows are removed, the #7 code stays with trigger Off / full scan Off / preview Off.
  Log AFLOG 8: header hold / steady; new fields sel (S+0x44) and Blow2 (0x4eb04); the field named "area" is the mode
  word 0x1dfd190; frame records 3 bytes when only the position changed (a 20 s clip fits 0x4000).
- 2 Jan, guided test in the AF_LOG build (NOT camera-tested): row "Guided test (test)" Off / Face AF. With the menu
  closed NOVA sets AF hold / AF steadiness for each of five clips (Stock; hold 1 s; Smaller steps; both; Stock with the
  camera's AF Sensitivity at its lowest), keeps the instruction on the screen, says when 15 s are over and goes on after
  the AF log file is written. AFLOG header carries "guided n/5". Log buffer 0x3c00 (test flavour ends 0x918f40, limit
  0x919000).
- 2 Jan, rc17log camera round (guided test, five clips; the camera's AF Sensitivity was -2 for all five clips, so the
  planned "lowest" comparison of clip 5 did not happen). Findings [log]:
  - The mode word 0x1dfd190 ("area") is 0x2004 while recording. So the search threshold W+0x16 comes from 0x4eb04
    (stock 60 -> W16 50 at 25p), not from 0x4eae8. 0x4eb04 is the recording threshold.
  - W+0x26 climbs only about 10-12.5 a second, so stock already waits about 4-5 s of low contrast before a search (not
    the 0.4 s / 1 s of the desk study, which assumed one count per AF frame).
  - The directed path (W+0x22 >= W+0x14, 0x4eae0) fired once in the round.
  - Smaller steps (0x4eaea / 0x4eaec / 0x4eafe halved) makes the wobble calmer but follows a distance change more
    slowly (drift 100-135 units/s against about 300 at stock): longer blur, then a full search.
  - The row "AF hold (test)" was mis-targeted: 1 s wrote 0x4eb04 = 60 = stock, so clips 2 and 4 ran the stock
    recording threshold. Its guard only accepted 60 / 120 for 0x4eb04.
  - The camera cuts toasts much shorter than NOVA's 78 characters: the guided texts were not fully readable.
- 2 Jan, test build changes after rc17log (AF_LOG only, aflog.c / aflog.h; NOT camera-tested; default build unchanged,
  payload end 0x90fbb4):
  - Row "Rec restart (test)" Stock / Sooner / Soonest replaces "AF hold (test)": 0x4eb04 = 60 / 36 / 24 (W16 50 / 30 /
    20 at 25p; at 10-12.5 counts a second about 4-5 s / 2.4-3 s / 1.6-2 s). 0x4eae8 stays stock and is not written.
  - Row "AF steadiness (test)" Stock / Half-way / Smaller: 0x4eaea / 0x4eaec / 0x4eafe = 128 / 256 / 256, 96 / 192 / 192,
    64 / 128 / 128. The guard accepts exactly these values (and 60 / 36 / 24 for 0x4eb04); otherwise nothing is written.
    Both rows: RAM only, stock at power-on and at the power-off screen.
  - Guided test v2 (row "Guided test (test)" Off / Face AF), five clips: 1 Stock / Stock, 2 Smaller + Soonest,
    3 Half-way + Sooner, 4 Smaller + Stock restart, 5 Stock / Stock (repeatability). Every text is 30 characters at
    most. Before a clip: "Clip n/5: press record". From the record start: 0-3 s "Sit back, still", 3-13 s "Sit still,
    talk", 13 s "Lean in now", 17 s "Sit back now", 22 s "Stop recording". After clip 5: "Test done. Card to PC" for
    30 s, rows Stock, row Off. The settings are not on the screen; the log header carries them.
  - Log AFLOG 9: header "clip n/5 rr <0x4eb04> steady <0x4eaea>" (live words); "dropped" now counts per file. New G
    line "G cue clip ms" when each cue starts (cue 0 sit back still, 1 talk, 2 lean in, 3 sit back, 4 stop).
  - The parked #7 code (AF step, step preview, Y / Z / W key records, Q pan records) is compiled only with
    -DAF_STEP=1; stubs keep feat.c / ovl.c unchanged. The room went to the log buffer: 0x3c00 -> 0x5400 (about 40 s of
    recording at about 530 bytes a second, the worst rc17log clips). Short legend line. Toast "AF log full: stop recording".
  - Sizes (agent worktree tree, size check only): AF_LOG release payload end 0x917540, test flavour 0x918f40 (limit
    0x919000).
  - Owner set-up: FHD 20M 25p, Continuous AF on, AF mode Face/Eye Detection, camera on a tripod, sit about 1 m away.
    Leave AF Sensitivity at the same value for all five clips (it was -2 in rc17log).
- 2 Jan, rc18log camera round (guided test v2, five clips; camera on a tripod, Face/Eye Detection, FHD 25p, Continuous
  AF on, the camera's AF Sensitivity -2 in all clips). Findings [log]:
  - Rec restart Soonest (0x4eb04 = 24, W16 20) together with Smaller steps (0x4eaea / 0x4eaec / 0x4eafe = 64 / 128 /
    128) followed the lean-in in 2.2 s and the sit-back in 2.9 s. Stock followed the lean-in in about 3 s by wobble drift
    and did not recover from the sit-back within 5 s.
  - Smaller steps with the stock recording threshold stayed blurred for 14 s. The smaller steps are therefore offered
    only together with the sooner restart.
  - The visible pulses on a still face are full searches from the directed path: W+0x22 reaches W+0x14 (u16 0x4eae0,
    stock 18). About one a second, each about 1000 units of lens travel for 15-100 units of net change. They fire in
    Stock too. Neither 0x4eb04 nor the step size controls them.
  - The subject reacts about 1-1.5 s after a cue. Poses of 4-5 s were too short.
- 2 Jan, test build changes after rc18log (AF_LOG only, aflog.c / aflog.h; NOT camera-tested; default build unchanged,
  payload end 0x90fbb4):
  - Row "Faster refocus (test)" Off / On replaces "Rec restart (test)" and "AF steadiness (test)". On: 0x4eb04 = 24 and
    0x4eaea / 0x4eaec / 0x4eafe = 64 / 128 / 128. Off: 60 and 128 / 256 / 256.
  - Row "Pulse guard (test)" Stock / 24 / 30: u16 0x4eae0 = 18 / 24 / 30. Firmware check [file]: program.plaintext.bin
    (base 0x20000) holds 0x0012 = 18 at 0x4eae0, the W+0x14 value logged in AF log round 1.
  - Both rows: RAM only, stock at power-on and at the power-off screen. The guard accepts exactly these values (Faster
    words: the two sets; 0x4eae0: 18 / 24 / 30); otherwise nothing is written. The words act from the next monitor
    (re)start.
  - Guided test v3 (row "Guided test (test)" Off / Face AF), six clips: 1 Stock; 2 Faster + guard 18; 3 Faster + guard
    30; 4 Stock; 5 Faster + 18; 6 Faster + 30. Before a clip: "Clip n/6: press record". From the record start: 0-3 s
    "Sit back, still", 3-18 s "Sit still, talk", 18 s "Lean in now", 24 s "Sit back now", 30 s "Stop recording". After
    clip 6: "Test done. Card to PC" for 30 s, rows Stock, row Off. Every text is 30 characters at most.
  - Log AFLOG 10: header "clip n/6 rr <0x4eb04> steady <0x4eaea> w14 <0x4eae0>" (live words). G cue lines as before.
    Log buffer stays 0x5400: about 40 s at 530 bytes a second; a v3 clip is about 33 s (17.5 KB).
  - Sizes (agent worktree tree, size check only): AF_LOG release payload end 0x917740, test flavour 0x918f40 (limit
    0x919000).
  - Owner set-up as in rc18log: FHD 25p, Continuous AF on, Face/Eye Detection, tripod, about 1 m away, AF Sensitivity
    unchanged for all six clips. Clips of about 32 s.
- 2 Jan, Face probe (test), AF_LOG build only (aflog.c / aflog.h; design, NOT camera-tested). Step 1 of
  docs/AF-FACE-DISTANCE.md: find the live face box. Replaces Faster refocus (test), Pulse guard (test) and guided test
  v3: those rows are gone and nothing writes 0x4eb04 / 0x4eaea / 0x4eae0 any more. The probe reads only.
  - Row "Face probe (test)" Off / On. With the menu closed: six poses of 5 s, no recording. Cues (30 characters at
    most, sent again every 2.5 s): "Sit back, hold still" -> snapshot 1, "Lean in, hold still" -> 2, "Sit back, hold
    still" -> 3, "Lean in, hold still" -> 4, "Turn head left a bit" -> 5, "Cover face with hand" -> 6 (face lost);
    "Saving n/6, hold still" for 0.4 s before each write (whether the chip stays during the write is not known); then "Probe done. Card to PC" for 30 s and the row goes Off. A
    recording stops the probe ("Probe stopped: recording").
  - Each snapshot: a:\FPRB01.BIN .. FPRB06.BIN (overwritten by the next run), 64-byte header (snapshot, tick, lens
    0x20bad4e, G+0x4e6, M+0, G+0x660, G+0x62c, focus mode, S+0x44, S+0x4a, window table) and the same RAM windows in
    every file: 0x1d00000..0x1e40000, 0x1f60000..0x1fa0000, 0x2010000..0x2060000, 0x20a0000..0x20c0000 (the busy parts
    of the 21 Dec live dump of 0x1d00000..0x20c0000; AF sequence, lens shadow, S, area records, W, candidate list,
    settings / UI structs, lens glue G; written in shift form so mkg80 does not relocate them). 2,031,680 bytes a file, copied through nova_scratch in 4 KB pieces. Write time
    not measured yet: the S line of the log gives it.
  - Log AFLOG 11: while the poses run the lens task logs nothing; NOVA's task adds an F line every 100 ms (pose, tick,
    lens 0x20bad4e, G+0x4e6, M+0, G+0x660, and the A line's words +0x158 / +0x15c / +0x160 of AF area records 0..3)
    and an S line per snapshot (ok, tick, write ms). The AFLOG file is written after pose 6.
  - Offline: `python developer/tools/af/fprobe_diff.py <folder with FPRB01..06.BIN>` ranks u16 / u8 / s16 words that
    are steady within a pose and grow 1.15-2.0x from sit back (1, 3) to lean in (2, 4), with bonuses for 4 adjacent
    halfwords (x, y, w, h or centre x, centre y, w, h), a change on the head turn and 0 / a large change when the face
    is covered; also a shrinking list and small flags that go to 0 in pose 6 (face count).
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (unchanged); AF_LOG release 0x917540;
    test flavour 0x918f40 (limit 0x919000).
  - Owner set-up: AF mode Face/Eye Detection, camera on a tripod, screen facing the owner, about 1 m, live view.
- 2 Jan, big text for guided tests (AF_LOG build only; NOT camera-tested; default build unchanged, payload end 0x90fbb4).
  The chip text is too small at 1 m and a colour alone is too much to remember. `big_say(word, colour)` (aflog.c) shows
  one to three words in 5x7 block letters of 50 x 77 px on a 720 x 89 band of the given colour across the middle of the
  screen (y 195..283); black letters on yellow / white / green, white on blue / magenta / red. One solid HUD element, no
  sprite memory: a solid colour with alpha 1 makes hud.c rows_write call big_row, which computes each row from the text
  (the ownership hash covers the letters); force on, so it is drawn over the camera's face frame. Letters
  A B C D E F G H I K L N O R S T U V only (others are gaps), 11 characters at most. The face probe band shows SIT BACK /
  LEAN IN / SIT BACK / LEAN IN / TURN HEAD / COVER FACE on blue / yellow / blue / yellow / magenta / white, SAVING on red,
  DONE on green; the chip toasts stay. Log buffer 0x5400 -> 0x5200 to make room (a face probe run writes about
  19.9 KB). Sizes (agent worktree tree, size check only): AF_LOG release 0x917740, test flavour 0x918f40 (limit 0x919000).
- 2 Jan, Face log (test), AF_LOG build only (aflog.c / aflog.h; design, NOT camera-tested; default build unchanged,
  payload end 0x90fbb4). Step 2 of docs/AF-FACE-DISTANCE.md after the Face probe snapshot round. Snapshot findings [RAM]:
  best face box lead = u16 corner box x0 y0 x1 y1 at 0x1da29e4 (FFFF = none; square; about 256 x 192 scale; centre
  moves with a head turn; size did not clearly follow distance); 0x1da29ec holds a pointer (seen 0x030f4c28) to an
  object with a u16 count at +0, flags at +8 and 188-byte entries from +0x10 (s16 +0 = -1 when free, s16 +2 id / link),
  probably a tracking / face list; weaker lead u32 fields 0x1d993b0..0x1d993c8. AF area records do not follow the face.
  A hand over the mouth does not lose the face.
  - Row "Face log (test)" Off / On replaces "Face probe (test)" (Off at every power-on; reads only). The snapshot code
    (FPRB files, about 6.9 s a write) is gone; tools/af/fprobe_diff.py stays for the old files.
  - With the menu closed, no recording: ten steps in big letters on the colour band, each with a toast (30 characters
    at most): SIT STILL 4 s (blue), LEAN SLOW 4 s (yellow), BACK SLOW 4 s (blue), LEAN FAST 3 s (yellow), BACK FAST 3 s
    (blue), SLIDE LEFT 3 s (magenta), SLIDE RIGHT 3 s (magenta), LEAVE SEAT 4 s (white, face out of frame), RETURN 3 s
    (blue), then SAVING (red, about 1 s before the write starts and until the AF log file is written) and DONE (green)
    until 20 s are over; the row goes Off.
    Letter W added to the big font. A recording stops the log ("Face log stopped: recording").
  - Samples during steps 1..9 (31 s): the lens task takes at most one every 30 ms (30 a second); if it does not call
    for 150 ms, NOVA's task samples instead (S line sampler 2; its rate is that task's tick). Budget (0x5200 - 1024)
    bytes for 31 s, about 644 bytes a second: while the buffer is ahead of it, a sample stores only the box and the
    lens (record 0xfb, B line, at most 15 bytes), so the box keeps up to 30 a second and the last steps are not cut;
    the other groups get the remaining budget (real rate known after the camera run). A sample = 46 halfwords: box 0x1da29e4 (4), pointer 0x1da29ec lo / hi + object count +0 + flags +8
    lo / hi (5; the object is read only when the pointer is 4-aligned in 0x01000000..0x03ff0000, else 0), entries 0..2
    first 16 bytes (3 x 8), 0x1d993b0..0x1d993c7 (12), lens 0x20bad4e (1). Only changed halfwords are stored (record
    0xfc / 0xfb dt groupmask {halfwordmask values}); a step starts with an 0xfd marker (step, sampler, tick) and a whole
    sample; an unchanged sample is stored after 200 ms.
  - Log AFLOG 12 ("AFLOG 12 facelog ..."): S <step> <sampler> <ms> lines and L / B <dt> lines with all 46 halfwords in
    hex (on B lines only the box and the lens are new, the other groups repeat older values), groups split by "|": x0 y0 x1 y1 | ptr lo, ptr hi, count, flags lo, flags hi | entry 0 | entry 1 | entry 2 |
    0x1d993b0..bb | 0x1d993bc..c7 | lens.
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (unchanged); AF_LOG release 0x917940
    (limit 0x918000); test flavour 0x918f40 (limit 0x919000).
  - Owner set-up: camera on a tripod, screen facing the owner, AF mode Face/Eye Detection, photo live view, sit about
    60 cm away; NOVA menu > Focus > Face log (test) = On, close the menu, follow the big words.
- 3 Jan, Face trigger (test) + guided face trigger test, AF_LOG build only (aflog.c / aflog.h; design, NOT
  camera-tested; default build byte-identical, payload end 0x90fbb4). Stage B of docs/AF-FACE-DISTANCE.md, from the face
  log round (rc23log) [log]: eye points at 0x1d993b0 = six u32 (1, A.x, A.y, B.x, B.y, 1) on a ~256 grid, FFFFFFFF with no
  face; eye distance d = |A.x - B.x| about 32-42 at 60 cm and 54 at 35 cm, still-face sd about 1.05, about 30 updates a
  second, no visible lag, dropouts up to about 0.8 s; d < 10 = one eye.
  - Lever [disassembly]: the video monitor 0x169bca adds 1 to W+0x26 (W = 0x1dfd218) when the contrast is under its lock
    level and zeroes it when not (0x169dc8 / 0x169dd0), then starts the full search (area state 7) when W+0x26 > W+0x16
    (0x169f48). NOVA writes W+0x26 = W+0x16 + 1: the search starts at the next low-contrast monitor pass, a sharp pass
    clears the value. Call chain 0x169bca <- 0x16a124 <- 0x16a422 <- 0x16c2a8 <- 0x274cf6 (three calls), and 0x274cf6 is
    the function whose tail call 0x275416 is the Rack focus / AF log hook. So the monitor and NOVA's write run in the
    same task, one after the other in each frame: no race. Worst cases: a write the monitor clears (no search, retried
    at the next sample) or a search that was not needed; both are stock behaviour. Aligned halfword store, RAM only.
    Not chosen: W+0x22 >= W+0x14 (directed path, area state 9 or 8 at 0x169fae / 0x169fbe from the camera's own
    contrast comparison r6 / r5, no low-contrast condition). rc18log showed these as the ~1000-unit pulses. If the log
    shows mostly failed tries with W+0x26 = 0, that path is the next one to study. No safe direction lever is known:
    the direction stays the camera's.
  - Rule (lens task, while recording; one sample a lens frame, at most one per 28 ms = 30 a second at 60 AF frames, 25
    at 50): d_ref = mean of the raw d while AF is settled (M+0 1 or 4, lens within 150 units of its anchor for 0.5 s, at
    least 8 samples, 1 s after the last trigger). Median of the last 3 samples; 3 medians in a row 6 % (at least 3 units)
    or more above d_ref = nearer, 9 % (at least 4) or more below = farther. Row Face trigger (test) On and focus not
    MF: W+0x26 is forced at each sample while M+0 == 1 and the mode word 0x1dfd190 is 0x2004, until the search starts;
    600 ms of monitor time without a search = a failed try (d_ref stays, a new try after 1 s, d_ref taken again after 3
    tries). Any search (M+0 == 3, also the camera's own) drops d_ref. 1 s without a face resets everything; shorter
    dropouts keep the state. Row Off: the same rule runs and is logged (ev 7 / 8), nothing is written.
  - Rows (Focus page, Off at every power-on): "Face trigger (test)" Off / On; "Guided face trigger" Off / On. The Face
    log (test) row, its sampler and its L / B / S records are gone (their job is done); big_say stays, with letter P.
  - Guided test, four clips: 1 Off, 2 On, 3 Off, 4 On (the test sets Face trigger). Before a clip PRESS REC (white band)
    with toast "Clip n/4: press record". From the record start: 0-3 s SIT BACK (blue) "Sit back and hold still", 3-10 s
    SIT STILL (blue) "Sit still, face the camera", 10-16 s LEAN IN (yellow) "Lean in now and hold", 16-22 s SIT BACK
    (blue) "Sit back now and hold", from 22 s STOP REC (red) "Stop recording now". After the stop SAVING (magenta)
    "Saving log, wait" until the clip's AF log file is written (1.5 s after the last record), then the next clip. After
    clip 4 DONE (green) "Test done. Card to PC" for 20 s, then both rows Off. The normal frame logger is off during the
    guided test.
  - Log AFLOG 13, header "AFLOG 13 facetrig clip n/4 trig <0/1> t .. bytes .. dropped ..". F line per sample: `F dt d
    dref w26 w16 w22 M ev lens` (record 0xfa, 10 bytes): d raw (0 = no face), dref (0 = none), W+0x26 read before NOVA's
    write (0 = cleared by the monitor, 1 = lost to the monitor's reset at 0x169dba when W+0x2b != W+0x2c (meaning
    unproven) and counted once, W16+1 = monitor not run since, W16+2 = counted), W+0x16, W+0x22, M+0, lens
    0x20bad4e. ev: 1 / 2 trigger nearer / farther (forced), 7 / 8 the same with the row Off, 3 search started while
    forcing, 4 no search in 600 ms, 5 d_ref taken, 6 face lost 1 s, 9 a search dropped d_ref. G lines `G cue clip ms` at
    each cue (0 sit back, 1 sit still, 2 lean in, 3 sit back, 4 stop). About 8 KB a clip; log buffer 0x5200 -> 0x5000.
  - Reading the log: the lever acts only in the monitor (M+0 == 1). A trigger during the hold after a search (M+0 == 4,
    2-4.4 s) waits until the monitor resumes (SIT BACK at 16 s can land there), so split the time from ev 1 / 2 to ev 3
    into time at M 4 and time at M 1 before calling the lever slow.
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (sha256 unchanged); AF_LOG release
    0x917740 (limit 0x918000); test flavour 0x918f40 (limit 0x919000).
  - Owner set-up: camera on a tripod, screen facing the owner, about 60 cm; AF mode Face/Eye Detection, focus lever AFC,
    AF Sensitivity 0, FHD 25p, Continuous AF on; NOVA menu > Focus > Guided face trigger = On, close the menu, record
    the four clips as the big words say.
- 3 Jan, facetrig round 1 camera results (guided face trigger, four clips Off / On / Off / On) [log]:
  - Nearer (lean in): forcing W+0x26 = W+0x16 + 1 started a search about 320-360 ms after the trigger, all in M+0 = 1,
    in the right direction; the lens made 80 % of the move in 0.9-1.4 s, against about 3.5 s or never with the row Off.
  - Farther (sit back): 0 of 5 forced tries started a search. The monitor clears W+0x26 at each pass because the
    contrast stays above its lock level, while the camera's own M+0 = 1 drift already moves the lens far at about
    200-250 units/s. Off takes about 2.5-3 s to 80 %; On was 0.5-1 s slower (the writes may disturb the drift, or noise).
  - One nearer trigger lost 2.1 s of its window in the M+0 = 4 hold.
  - False triggers came only from a d_ref taken during the first blurred refocus after the record start (blur shrinks d
    by about 3 units at d about 37). None while sitting still in On clips.
  - Settled (lens, d) pairs: d 33 -> 1170, d 48 -> about 1735-1764, d 55 -> about 1930: roughly lens = 3070 - 62700 / d,
    with an offset per session (one clip: d 43 sharp at 1303). So the offset must come from the lens at each d_ref.
- 4 Jan, Face trigger (test) v2, AF_LOG build only (aflog.c / aflog.h; design, NOT camera-tested; default build
  byte-identical, payload end 0x90fbb4).
  - Correction [disassembly]: in M+0 = 1 the camera runs 0x16b05e -> 0x16ae1a -> monitor 0x16a76e (dispatch by M+0 at
    0x16c676). 0x169bca, named in the 3 Jan entry, is the M+0 = 2 variant (via 0x16a422). Both apply the same
    W+0x26 > W+0x16 test (0x16ac76 in 0x16a76e), so the nearer lever stands. 0x16a76e sorts the three wobble positions
    W+0x2e / 0x30 / 0x32 with their contrasts (area record +0x4c..): r7 = contrast at the lowest position (far; larger =
    nearer), r6 = at the highest. It counts W+0x26 up when all three contrasts are under the lock level or all three are
    flat, and clears it otherwise (0x16a9c0..0x16a9f4). A visible slope, as in a sit-back drift, clears it: this
    explains the failed farther tries.
  - Farther lever [disassembly]: the directed path. If W+0x26 <= W+0x16 and the hold test does not apply (state 3:
    W+0x20 >= W+0x10, W+0x26 = 0, M+0x1e | M+0x20 = 0), then when W+0x22 >= W+0x14 (0x16acba) the monitor returns 9 if
    r7 > r6 or 8 if r6 > r7. There is no lock-level condition. 0x16b05e then sets the search direction S+2 = 0xff (far) or 1
    (near) and starts the search (M+0 = 3). The same sign holds for DFD: at 0x27eab6 S+0x758 = 1 when the DFD position
    is above the lens. The drift uses the same comparison: state 5 (r7 > r6) sets W+0x71 = 2 and the wobble step
    W+0xe = -step (far), state 4 sets W+0x71 = 1 and +step (0x16b42a..0x16b43a, 0x16b380..0x16b3aa). NOVA writes
    W+0x22 = W+0x14 + 2 only while W+0x71 == 2, so the forced search is normally the stock directed search toward far.
    The direction is decided by the next pass's own comparison: if the slope flips, state 8 (near) follows. The E
    line's sdir shows the actual direction. The sign of S+2 comes from the code that writes it (drift sign, DFD branch
    at 0x27eab6); how the M+0 = 3 search code uses it was not traced.
    The camera counts W+0x22 up itself during a steady drift (to 18 on lean-ins) and fires the same path later.
  - Safety of the lever: it runs in the same task as the monitor and after it (hook 0x275416 at the tail of 0x274cf6).
    The write is one aligned RAM halfword, it takes a stock path, and the search still ends on contrast. The direction
    comes from the camera's own contrast comparison, one pass after NOVA's read. 0x169b2a (a scene change test) can zero
    W+0x22 in a pass: the next sample writes again. Confidence: high that the path and its direction are as read, medium
    that the search takes the lens to the new focus (rc18log: stock directed searches on a still face travelled about
    1000 units and came back).
  - Not chosen for farther: a jump to a predicted lens position. S+0x754 (DFD target) and S+0x758 (DFD direction) are
    written by 0x27e700 inside the pass that starts a full search (state 7), so a hook write comes too late, and the
    search reads S+0x754 only while G+0x2a0 bit 2 is set (0x27db50). W+0xe / W+0x71 (wobble step and direction) and
    W+0x74 (the position the wobble steers to when W+0x71 = 0, read at 0x16b38c against G+0x194) are further
    candidates; they were not traced further. Command 0x1f (Rack focus) works only in MF.
  - p1 (the jump model), logged only: at each trigger p1 = lens_ref + 62700 * (d - d_ref) / (d_ref * d), which is
    lens = a - 62700 / d with a taken from lens_ref / d_ref. It is clamped to S+0x0c / S+0x0e and goes into the E record.
    The log shows whether the lens settles near p1.
  - M+0 = 4 (hold) runs 0x16c81c / 0x168cee, which do not run the monitor and do not use W+0x26 (they use M+0x1a..0x28).
    Writes during the hold are neither counted nor cleared, so the 600 ms of a try count only M+0 = 1 time (as in v1).
    At the first M+0 = 1 sample after a hold the try ends if the median is back inside the band (ev 11). Entering
    M+0 = 1 (0x166772 -> 0x166508) zeroes W+0x20..0x26, so a forced W+0x22 left over a hold is cleared. No lever to end
    the hold early was found.
  - Rule changes: d_ref needs the lens within 150 units of its anchor for 1 s in M+0 = 1 (0.5 s in M+0 = 4), because a
    drift of 200-250 units/s passed the 0.5 s test. Before the first search that ends after the record start it needs
    2 s. There are no triggers and no d_ref for 1 s after any search ends. The farther threshold is 12 % (at least 4
    units); nearer stays 6 % (at least 3). d_ref also stores the lens (lens_ref).
  - Row "Face trigger (test)" On: nearer forces W+0x26 as in v1; farther forces W+0x22 as above, both while M+0 = 1 and
    the mode word is 0x2004, until the search starts, the try ends after 600 ms, or the median is back inside the band
    when the monitor resumes after a hold. Row Off: the
    same rule is logged, nothing is written.
  - Log AFLOG 14, header "AFLOG 14 facetrig2 clip n/4 trig <0/1> w14 <W+0x14> w16 <W+0x16> t .. bytes .. dropped .." (w14 / w16
    latched at the last sample with the mode word 0x2004, that is while recording; 0 if none).
    F line (record 0xfa, 11 bytes): `F dt d dref w26 w20 w22 w71 M ev lens`. Changed from AFLOG 13: w16 is gone (it is in
    the header), and w20 (W+0x20) and w71 (W+0x71, drift direction 1 near / 2 far) are new. New ev values: 10 = a search
    ended, 11 = the median was back inside the band when the monitor resumed after a hold. ev 2 now means a farther trigger that forces
    W+0x22. New E line (record 0xfb, 9 bytes) `E kind dref d lref p1 sdir`: kind 1 / 2 = a trigger nearer / farther,
    with lens_ref and p1; kind 3 / 4 = a search starts (forced / the camera's own), where sdir = S+2 (1 near, -1 far,
    0 none). Log buffer 0x5000 -> 0x4800 (a 25 s clip is about 8.3 KB).
  - Guided test unchanged: four clips, 1 Off, 2 On, 3 Off, 4 On, with the same cues and big words.
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (byte-identical); AF_LOG release
    0x917140 (limit 0x918000); test flavour 0x918b40 (limit 0x919000).
  - Owner set-up as in round 1: camera on a tripod, screen facing the owner, about 60 cm; AF mode Face/Eye Detection,
    focus lever AFC, AF Sensitivity 0, FHD 25p, Continuous AF on. NOVA menu > Focus > Guided face trigger = On, close
    the menu, then record the four clips as the big words say.
- 4 Jan, facetrig round 2 camera results (guided face trigger v2, four clips Off / On / Off / On) [log]:
  - Farther through the directed path (W+0x22 = W+0x14 + 2 while W+0x71 == 2) WORKS: on sit back the lens made 80 % of
    the move in 1.1-1.2 s (Off: 2.0 s and more than 3.8 s), and the video is sharp 0.5 s or more sooner. The search
    starts 160-400 ms after the trigger, goes far and overshoots by about 140-155 units.
  - Nearer through W+0x26 (full search) is a gamble: fine in round 1 (0.7-1.4 s), but in round 2 clip 4 the full scan went
    the wrong way to the end stop (3.1 s). The camera's own directed near search (clip 2) took 1.3 s.
  - One false farther trigger (clip 4): d_ref 36 was taken at 2.1 s while the lens drifted 1482 -> 1128. The 2 s rule
    did not catch a slow drift.
  - The E line's sdir (S+2 at the first M+0 = 3 sample) was 0 in every search, also in clearly far searches. Cause: see
    the v3 entry (S+2 is a request byte that is consumed when the search starts).
  - p1 model: lens = lens_ref + 62700 (d - d_ref) / (d d_ref) matches the settled lens within about +-120 units (median
    about 60) when it is fed the settled d after the move and a lens_ref taken while settled. The logged p1 used the d
    at the trigger (mid-move) and a stale lens_ref.
- 5 Jan, Face trigger (test) v3 + Face jump, AF_LOG build only (aflog.c / aflog.h / feat.c under AF_LOG; design, NOT
  camera-tested; default build byte-identical, payload end 0x90fbb4).
  - Search direction [disassembly]: 0x16b442 (the M+0 = 1 code after monitor results 7..11) writes S+2 (base register =
    RK_S 0x1df5840): results 8 / 11 -> 1 (near), 9 / 10 -> 0xff (far), 7 -> S+0x758 (DFD direction from 0x27e700). The
    change to M+0 = 3 (0x16c9fc -> 0x166772 case 3) calls 0x27d93c(4) in the same pass, and its case 4 (0x27d9dc)
    consumes the request: if S+0x210 == 0 and S+2 is 1 or -1, then S+0 = S+2 and S+2 = 0; if S+2 is 0 the direction is
    the lens data value 0x28760a compared with S+0x6c0 (1 or -1); if S+0x210 != 0, S+0 = -S+1. Then S+1 = S+0. So S+2 is
    always 0 once M+0 = 3 is visible. The search direction is S+0 (s8, 1 near / -1 far; it can change during the search,
    for example at an end stop) and S+1 is the direction the search started with. This also explains the wrong-way
    full search: with no DFD direction, the full search (result 7) takes its direction from 0x28760a vs S+0x6c0, not
    from the contrast. No start or target word for the directed search was found that could take p1; S+2 only chooses
    the direction, and for result 7 it is overwritten with S+0x758 in the same pass.
  - Nearer now uses the directed path too: W+0x22 = W+0x14 + 2 while W+0x71 == 1 (drift toward near; the monitor then
    returns 8 = near search). Only if W+0x71 was never 1 while forcing in the first 300 ms of M+0 = 1 time, NOVA writes
    W+0x26 = W+0x16 + 1 as before (ev 12), and the try's 600 ms start again there (round 1: W+0x26 needs 320-360 ms).
    The E line at the search start gives the path used (1 W+0x22, 2 W+0x26).
    Farther is unchanged from v2.
  - d_ref and lens_ref only when settled: a settled window is M+0 1 or 4, the lens (0x20bad4e) within 80 units from
    lowest to highest (+-40 around the middle) and the median of d within 4 units. It is settled after 1 s in M+0 = 1
    or 0.3 s if M+0 = 4 at that moment, with at least 8 face samples. Until a search that started while recording has
    ended it needs 2 s (a search already running at the record start does not count). Not within 1 s of a trigger or of
    a search end. Replay of the round 2 logs (host script): the v2-style rules took d_ref during the start drift
    (clip 2, lens_ref 1411 while the lens went to about 1170), during a slow drift (clip 3, lens_ref 1560 at d 32) and
    during a lean-in (clip 1, d still rising); with these rules those are gone and the good ones stay. The band is +-40,
    not +-30: the M+0 = 1 wobble spans 35 units in most clips but about 80 in clip 1, where +-30 gave no d_ref before
    the lean-in; +-45 took d_ref during the first refocus. Limit: a lens that stands still out of focus (row Off, camera
    slow) still counts as settled (clip 3 at 19.3 s). lens_ref = the middle of the window's lens range. While d_ref stands, each later settled
    window with the median inside the band refreshes lens_ref and dl (the d at lens_ref) (ev 13), so the model pair
    cannot go stale. A search drops d_ref but keeps lens_ref / dl.
  - p1 is logged at the trigger (E kind 1 / 2) and again when d has settled after it (E kind 5): the first 12 samples in
    a row within 3 units whose first-half and second-half means differ by 1 or less, at most 4 s after the trigger, with
    lens_ref / dl as they were at the trigger. A replay of the round 2 logs with 4 samples within 2 units fired during the
    move (d still falling); with 12 samples the p1 errors on the On clips were about 40-60 units.
  - Face jump [desk study + this build]: command 0x1f (the Rack focus plain move) has no focus-mode check in firmware; the
    send path 0x2743e6 -> 0x27273e only checks the lens busy gate and sets / clears G+0x6be bit 0x200 by its result. The
    video wobble is relative (cmd 0x22 with step W+0xe), so it goes on around the new position. Rack focus keeps its MF
    gate rk_ok(); the jump uses a separate gate rk_ok_afc() in feat.c: focus not MF, S+0x6cd == 0, G+0x4e3 == 1 and the
    lens not busy. Busy [disassembly]: 0x27273e calls 0x2726d0, which is 1 for cmd 0x1f while G+0x43d bit 0 or G+0xa00
    is set; then the command goes to a deferred queue (0x1d9bc48) and 0x27273e returns 1 (refused) only if that queue is
    full. Not busy: immediate list at 0x202bdac + 0x64 (10 entries), return 0. 0x2743e6 clears G+0x6be bit 0x200 on
    refusal and sets it on acceptance only while [0x1d9ba98] == 1. The suggested busy test 0x202bc64 bit 7 is not used:
    it is a constant lens-info flag (0x80, 23 Dec) and would block every jump.
    Row Face trigger (test) now has Off / On / On + jump (a separate row did not fit: .data is 20 bytes under its 8 KiB
    slot and a menu row is larger). With On + jump, after a trigger in either direction NOVA waits for the last 4 face
    samples to be within 2 units, computes p1 from that d and the lens_ref / dl of the trigger, clamps it to S+0x0c /
    S+0x0e and to at most 1200 units from the lens, and sends one cmd 0x1f to p1 from the lens hook. Conditions at the
    send: recording, mode word 0x1dfd190 == 0x2004, M+0 1 or 4, and rk_ok_afc(). A refused send (flag 8) is logged and
    tried again until the 400 ms are over. While the lens moves (until it is within 30 units of p1, at most 1.2 s) and
    300 ms after, NOVA writes W+0x26 = 0 and W+0x22 = 0 every lens frame; a camera
    search (M+0 = 3) ends this at once. The jump drops d_ref (a new one is taken when settled). If no jump was sent within
    400 ms of the trigger, the v3 directed force runs instead (ev 14). Lens units: 0x20bad4e (lens under AF, the unit of
    p1) and G+0x4e6 (the cmd 0x1f unit) read the same in the face probe log (AFLOG 11).
    Replay of the jump rule on the round 2 logs: the last 4 samples within 2 units often come while the face still
    moves (d stands still for a few samples mid-move), so the target lands short: clip 2 sit back jumps to about 1450
    (lens settled at 1166), clip 4 lean-in to 1451 (settled about 1880). 5 samples gave the same targets. After a jump
    d_ref is dropped, so no new trigger follows for at least 1-2 s; the camera's own AF has to finish the move.
  - Log AFLOG 15, header "AFLOG 15 facetrig3 clip n/6 trig <0/1> jump <0/1> w14 .. w16 .. t .. bytes .. dropped ..".
    F line (record 0xfa, now 12 bytes): `F dt d dref w26 w20 w22 w71 M ev lens s6cd`; new at the end: S+0x6cd. New ev
    values: 12 nearer falls back to W+0x26, 13 lens_ref / dl refreshed, 14 no jump within 400 ms (directed force from
    now), 15 jump sent. E line (record 0xfb, now 12 bytes): `E kind dref d lref dl p1 sdir scur path`; new: dl (the d
    at lens_ref), sdir = S+1 (start direction, replaces S+2), scur = S+0 (current direction), path (kind 3: 1 W+0x22
    was written, 2 W+0x26, 0 none); new kind 5 = p1 with the settled d (d = mean of the 12 samples). For kind 1 / 2 / 5
    lref / dl are the pair taken at the trigger. New J line (record 0xfc) `J target lens flags d` at each jump: target
    p1 after the clamps, lens before the send, flags 1 = G+0x6be bit 0x200 set before the send, 2 = set after, 4 =
    [0x1d9ba98] == 1 (then flag 2 is exact), 8 = refused (flag 4 and bit clear after), d = the settled d used. Log buffer 0x4800 -> 0x4000 (round 2 clips
    wrote 7.1-7.3 KB).
  - Guided test: six clips, same cues and big words. Row Face trigger (test) per clip: 1 Off, 2 On, 3 On + jump, 4 Off,
    5 On, 6 On + jump. Toast "Clip n/6: press record".
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (byte-identical); AF_LOG release
    0x917340 (limit 0x918000); test flavour 0x918940 (limit 0x919000).
  - Owner set-up as in round 1: camera on a tripod, screen facing the owner, about 60 cm; AF mode Face/Eye Detection,
    focus lever AFC, AF Sensitivity 0, FHD 25p, Continuous AF on. NOVA menu > Focus > Guided face trigger = On, close
    the menu, then record the six clips as the big words say.
- 5 Jan, facetrig round 3 camera results (guided face trigger v3, six clips Off / On / On + jump x 2) [log]:
  - Directed nearer (W+0x22 = W+0x14 + 2 while W+0x71 == 1) went the right way in 3 of 3: the lens made 80 % of the
    lean-in move in about 1.0 s (Off: 2.7-4.2 s). Kept.
  - Directed farther (while W+0x71 == 2) started toward near in 2 of 3 and ran to the near end first (+2.3 s); round 2
    was 2 of 2 right. The monitor's 8 / 9 comes from its own r7 / r6 contrast comparison in that pass (0x16acba area),
    not from W+0x71, so W+0x71 is not a reliable gate.
  - Face jump: the gate "4 samples within 2 units inside 400 ms" blocked every jump during real moves (d keeps changing
    0.9-1.2 s after a trigger). The one jump sent (clip 6) was accepted (flags 6), the lens was at the target in about
    0.2 s and held 1.4 s in M+0 = 1 with no fight and no search: cmd 0x1f works under AFC.
  - p1 = lens_ref + 62700 (d - d_ref) / (d d_ref) missed the settled lens by a median of about 140 (100-290), more at
    small d.
  - No false triggers while still, but d_ref came late (9.4-9.7 s) or not at all: in clip 6 the M+0 = 1 wobble spanned
    84 units (band 80) and d 25-31 noise broke the median band 4; after a camera search none came until 20.9 s.
- 6 Jan, Face trigger (test) v4, AF_LOG build only (aflog.c / aflog.h; design, NOT camera-tested; default build
  byte-identical, payload end 0x90fbb4; feat.c unchanged).
  - Monitor comparison, readable [disassembly]: 0x16af7e calls the monitor 0x16a76e with r0 = the area record of S+0x47
    (0x1df6040 + k x 0x188) + 0x78. It sorts the wobble positions W+0x2e / 0x30 / 0x32 (0x1dfd246 / 48 / 4a, s16,
    0x8000 = none) and takes the u16 contrasts at record + 0x4c + 2 i: r7 = at the lowest position, r6 = at the highest
    (0x16a784..0x16a826). 0x16accc: r7 > r6 returns 9 (far), r6 > r7 8 (near), equal 7 (full search). record + 0x4a
    holds the monitor's last state (4 near, 5 far, 6 peak in the middle, or its result 3 / 7..12). NOVA repeats the sort
    (same tie rules) on the current contrasts: reads only, index bounded (k < 74). It is the current contrast set, one
    pass ahead of the monitor's own comparison at the next pass.
  - Farther: the jump gives the direction. At the trigger, without a stability wait, one cmd 0x1f to lens + 65 % of
    (p1 - lens), p1 from the current median d (d still shrinks and p1 is off by about +-140, so it stops short). Gates as
    rk_ok_afc (not MF, S+0x6cd 0 or 3, G+0x4e3 == 1, lens not busy) plus recording, mode word 0x2004, M+0 1 / 4. A closed
    gate or a refused send is tried again each sample for 400 ms. W+0x26 = W+0x22 = 0 at the send, during the move and
    300 ms after; a jump also ends the directed force.
    Then, once the move is over, no search runs and d has settled (E kind 5, or the current median from 1.2 s after the
    trigger), if |p1s - lens| > 150 one correction jump to lens + 85 % of (p1s - lens) (at most one; a camera search
    after the first jump cancels it). If no first jump went out in 400 ms: the directed force W+0x22 = W+0x14 + 2 only on
    samples where NOVA's comparison points far (else nothing, camera drift); when it stops pointing far, a forced W+0x22
    is set back to 0. The comparison can still flip inside the monitor's own next pass. p1 not at least 30 units farther
    than the lens: no send on that sample (E kind 7, once), tried again until the 400 ms are over.
  - Gate change [round 3 logs, F line s6cd]: S+0x6cd was 3 in every M+0 = 1 sample of all six clips (208-576 samples a
    clip) and 0 in M+0 = 4 (hold). With S+0x6cd == 0 the jump gate opened only in holds (after the three farther triggers
    first 2.0-3.0 s later, after the camera's own search). The firmware's cmd 0x1f path 0x2743e6 -> 0x27273e tests only
    the busy gate 0x2726d0, so rk_ok_afc now accepts S+0x6cd 0 or 3 (rk_ok for Rack focus still needs 0). Risk to watch:
    a jump in the middle of the wobble (relative cmd 0x22 moves) can leave the monitor comparing contrasts from before and
    after the jump; a busy lens refuses the send (flag 8) and it is retried. NOT camera-tested.
  - Nearer: the v3 directed force. With On + jump also the correction jump after the directed search has ended, under
    the same rule (|p1s - lens| > 150, no search running).
  - d_ref: lens band 80 -> 100 (a replay of round 2 with 90 took d_ref during the first refocus; a false farther trigger
    now moves the lens at once, so watch for it); median band 5 while the smallest median in the window is below 32 or M+0 is 4 (else 4);
    after a camera search that started while recording, d_ref after a 0.6 s settled window, also in M+0 = 4 (the 1 s
    block after a search end still holds for triggers).
  - Row "Face trigger (test)" Off / On / On + jump: On = nearer directed + farther jump and correction; On + jump = also
    the nearer correction. Guided test unchanged: six clips 1 Off, 2 On, 3 On + jump, 4 Off, 5 On, 6 On + jump.
  - Log AFLOG 16, header "AFLOG 16 facetrig4 clip n/6 trig .. jump .. w14 .. w16 .. t .. bytes .. dropped ..".
    F line (record 0xfa, 13 bytes): `F dt d dref w26 w20 w22 w71 M ev lens s6cd cmp mst`, new cmp (NOVA's comparison:
    1 far, 2 near, 0 equal / none) and mst (record + 0x4a). ev 14 now = no farther first jump in 400 ms (comparison-gated
    force from now), ev 15 = a jump was sent (first or correction). J line (record 0xfc, 9 bytes): `J kind aim target
    lens flags d`, new kind (1 first, 2 correction) and aim (65 / 85 %). E line unchanged, new kinds: 6 = correction
    check (p1 = p1s, d = the d used; path 0 not needed, 1 sent next, 2 dropped by a camera search after the farther jump,
    3 4 s passed, 4 not sent in 400 ms), 7 = farther: p1 not farther than the lens (first time in a try).
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (byte-identical); AF_LOG release
    0x917740 (limit 0x918000); test flavour 0x918d40 (limit 0x919000); .data unchanged (20 bytes under its slot).
  - Owner set-up as in round 1: camera on a tripod, screen facing the owner, about 60 cm; AF mode Face/Eye Detection,
    focus lever AFC, AF Sensitivity 0, FHD 25p, Continuous AF on. NOVA menu > Focus > Guided face trigger = On, close
    the menu, then record the six clips as the big words say.
- 7 Jan, Face trigger (test) v5, AF_LOG build only (aflog.c; design, NOT camera-tested; default build byte-identical,
  payload end 0x90fbb4; aflog.h and feat.c unchanged).
  - Round 4 (v4 + 5550cf3) [log, owner's clips]: farther: all 10 jumps accepted (flags 6). Every first farther jump went
    out in M+0 = 1 with S+0x6cd = 3, moved the lens about 110 units in 40 ms and then stalled; the wobble held it for
    1.3-1.6 s. The correction jump (about 1.5 s later, once d settled) was followed by a steady 400-600 u/s move that landed
    within 30-70 units (the logs show that move is the camera's own drift, see below). Farther total 2.4-3.0 s (Off: 5.0-5.7 s): reliable, but the first jump is wasted. Nearer: the directed
    force (W+0x22 while W+0x71 == 1) went the wrong way in 2 of 4 clips (2.2 s each); cmp was 2 (near) at the trigger
    but 1 (far) at the search start. Nearer correction jumps in M+0 = 4 moved fully and fast. No false triggers in the
    still window; d_ref timing kept.
  - Stall cause [disassembly, reads only]: the lens hook 0x275416 is the tail of 0x274cf6, just before 0x27444a, the lens
    command dispatcher. 0x27444a switches on S+0x6cd: 0 sends nothing (holds), 1 cmd 0x1f to S+0x6d8, 2 cmd 0x20 (speed
    S+6) to S+0x6d8 or to the end 0x7fff / 0x8000 by S+0, 3 cmd 0x22 = the wobble (period W+0xc -> G+0x3f2, step W+0xe ->
    G+0x3f4, then W+0xe = 0), 4..7 cmds 0x21 / 0x23 / 0x25. In case 3 the send is skipped only if 0x16cf04() == 1 (G+0x93c
    == 0 and a lens id G+0x4ec in 0x1008 / 0x1015 / 0x1022 / 0x1025) and W+0xe == 0; otherwise a cmd 0x22 goes out every
    pass. So in M+0 = 1 (S+0x6cd = 3) NOVA's cmd 0x1f and the wobble's cmd 0x22 are both queued in the same pass, 0x1f
    first. Queue (correction of the v3 / v4 text and of the feat.c comment at rk_ok_afc): 0x2726d0 returns 1 when G+0x43d
    bit 0 and G+0xa00 are both clear, and also when either is set for the listed commands (0x1f, 0x20, 0x22 among them),
    so for cmd 0x1f / 0x22 it always returns 1 and 0x27273e always takes 0x272768: the table with one slot per command id
    at 0x1d9bc48 (a second send of the same id before it is drained only rewrites that slot). The list 0x202bdac + 0x64
    (10 slots) takes only the other commands while the lens is busy. 0x27273e returns 1 (refused) when 0x273ea0 gives
    0xff. 0x272b16 drains the table in the order 0x1f, 0x20, 0x21, 0x22, 0x23, 0x25, so 0x1f goes out and the wobble's
    0x22 follows it. The busy test in rk_ok_afc (G+0x43d bit 0, G+0xa00) is NOVA's own restriction, not the firmware's;
    a closed gate (-1) is not logged. If round 5 shows a stalled lens with no J kind 3 lines, suspect that gate. The packet builders 0x27296a (0x1f: target G+0x3f0, direction G+0x3f6) and 0x273fb0
    (0x22: G+0x3f2 / G+0x3f4) write the same lens packet (code G+0x562, words at +6 / +8), one command at a time.
    [inferred] the lens runs the latest command, so the relative cmd 0x22 right after NOVA's 0x1f ends the absolute move
    after about one frame (110 units in 40 ms at 25p fits). In holds (S+0x6cd = 0) nothing follows, which fits the full,
    fast M+0 = 4 jumps. Round 4 logs (developer/out/clips_20261231/facetrig_round4, lens 0x20bad4e, new value every
    80 ms) agree: the farther correction jumps also went out in M+0 = 1 with S+0x6cd = 3 and also moved only about 110
    units (clip 2: 1683 -> 1571, then 1593 / 1569 / 1593 for 0.4 s); the steady 400-600 u/s that followed was the
    camera's own drift (W+0x71 = 2, steps of 30-55 units a lens value, 1566 -> 1042), not NOVA's move. The nearer
    corrections in M+0 = 4 with S+0x6cd = 0 moved the whole way (clip 3: 1672 -> 1892 -> 1940).
    W+0x22 / W+0x26 are the monitor's counters: zeroing them (v4, kept) does not stop cmd 0x22. Zeroing W+0xe stops it
    only for the lenses where 0x16cf04() == 1, so v5 does not write W+0xe.
    Better way (not built): while a jump moves, keep 0x27444a from sending the wobble's cmd 0x22, for example a hook
    that skips case 3 while NOVA's move runs, or hand the move to the firmware's own case 1 (S+0x6d8 = target, S+0x6cd
    = 1), which is how the search's start move goes out (0x166a16..0x166a28). Both change engine state and need their
    own study; cmd 0x20 with a speed (Rack focus style) would be overridden the same way.
  - Farther first jump re-send: after the first send, on each later sample (28 ms) while the move is short (|lens -
    target| > 30 and the lens came less than 20 units nearer to the target since the last sample) NOVA sends cmd 0x1f to
    the same target again. It stops within 30 units, 800 ms after the first send, or when a camera search starts (M+0 =
    3). Gate as the first jump (rk_ok_afc, recording, mode word 0x2004, M+0 1 / 4); a closed gate or a refused send waits
    for the next sample. W+0x26 = W+0x22 = 0 every lens frame during the move and 300 ms after, as in v4. Each sample
    with a send gives a J line, kind 3. The correction jump is unchanged (85 %, once d settles, |p1s - lens| > 150): if
    the re-sent first jump landed within 150 it is not sent (E kind 6 path 0).
  - Nearer (and farther fallback): the directed force W+0x22 = W+0x14 + 2 is written only on samples where NOVA's
    comparison ft_cmp agrees with the trigger (nearer: cmp 2, farther: cmp 1), and a forced W+0x22 is set back to 0 as
    soon as it stops agreeing, and at a try end (ev 4 / 11). If cmp never said near in the first 300 ms of M+0 = 1 time
    of a nearer try, W+0x26 = W+0x16 + 1 as in v3 / v4 (ev 12). Try end rules unchanged.
  - Search direction flip (owner's idea: turn the camera's search around when it goes against NOVA's trigger)
    [disassembly, reads only]. NOT built, because writing S+0 after the search has started is inconsistent:
    - In the pass that enters M+0 = 3, 0x166772 calls 0x27d93c(4) (0x16690c) and then 0x27da1e(4) (0x166a06).
      0x27d93c case 4 (0x27d9dc): if S+0x210 == 0 and S+2 is 1 / -1, S+0 = S+2 and S+2 = 0; S+2 == 0: S+0 from 0x28760a
      vs S+0x6c0; S+0x210 != 0: S+0 = -S+1. Then S+1 = S+0. Other cases: 6 S+0 = S+1, 9 S+0 = -1, 5 S+0 = S+0x6d6.
    - 0x27da1e(4) derives the search from S+0 in the same pass: the start point S+0x24 (case 4, 0x27dc02: the lens
      minus S+0 x step, several lens-dependent arms), clamped to S+0x0c..S+0x0e, and the end S+0x26 = S+0x0e with S+0x28
      = 0x7fff when S+0 == 1, else S+0x26 = S+0x0c with S+0x28 = 0x8000 (0x27dd1c..0x27dd34). Then 0x166a16: S+0x6d8 =
      S+0x24 and S+0x6cd = 1, so 0x27444a sends cmd 0x1f to that start point in the same pass, after NOVA's hook.
    - The dispatcher 0x27444a reads S+0 on every pass (direction bits G+0x3f6 / G+0x3f7, cmd 0x20 end 0x7fff / 0x8000).
      S+0x26 / S+0x28 (end limit) are written only by 0x27da1e (0x27dd22 / 0x27dd28) and at 0x27f084 / 0x27f088 (S+0x24 =
      S+0x0c, S+0x26 = S+0x0e, with S+0 = S+1 = r6 just before: a restart of the search), so a later flip of S+0 leaves
      the end limit pointing the old way. S+0x6d8 (the move target) is written in about 30 places of the M+0 = 3 code
      (0x166a1a..0x169b0a, 0x2746a2..0x275392, 0x27f04a); whether those targets are computed from S+0 was not traced,
      and neither was the peak detection (S+0 readers 0x280482..0x2813e8; 0x2822be sets S+0 = S+1). Safety of a mid-search
      flip is therefore unproven, which is the reason it is not written. Also, ft_frame's samples are 28 ms apart, so the
      start move (same pass, after the hook) can already be out.
    - Cleaner point: redirect the call "bl 0x27d93c" at 0x16690c to a small wrapper that, while a face trigger try
      is active and S+0x210 == 0, writes S+2 = 1 (nearer) or 0xff (farther) and then continues into 0x27d93c. The
      firmware then sets S+0, S+1 and every derived field itself, and result 7 (full search) also gets NOVA's direction.
      It runs in the same task, earlier in the pass than the lens hook, so NOVA's try state is still set. 0x16690c is
      the M+0 = 3 entry: it lies in case 3 (0x1668c8) of the tbb at 0x1667a0 in 0x166772. The other callers of 0x27d93c
      are 0x166bfc (argument 5: S+0 = S+0x6d6), 0x166eb4 and 0x27f232 / 0x27f2f2 (arguments not read). Size not
      measured: a 4-byte code patch with original-byte check and warm-restart restore like RK_SITE, a Thumb wrapper of
      about 20 bytes and the install / remove logic; with 0xc0 bytes free in the test build it is tight and may need
      room found elsewhere.
      The E line kind 3 / 4 at each search start already logs S+1 / S+0, so a wrong start direction shows without a new
      record.
  - Log AFLOG 17, header "AFLOG 17 facetrig5 clip n/6 ...". F and E lines unchanged. J line (record 0xfc, 9 bytes,
    layout unchanged) `J kind aim target lens flags d`: new kind 3 = the first jump sent again; aim = the accepted
    re-sends so far, counting this one (a refused one, flag 8, leaves the count unchanged), d = 0. Legend line "# F ...; J kind aim|n target ...".
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (NOVA.BIN and GX80LDR_nova.BIN
    byte-identical to v4); AF_LOG release 0x917740 (limit 0x918000); test flavour 0x918f40 (limit 0x919000, was
    0x918d40); .data unchanged (0x1fec).
  - Owner test, unchanged from round 4: camera on a tripod, screen facing the owner, about 60 cm; AF mode Face/Eye
    Detection, focus lever AFC, AF Sensitivity 0, FHD 25p, Continuous AF on. NOVA menu > Focus > Guided face trigger =
    On, close the menu, then record the six clips as the big words say (1 Off, 2 On, 3 On + jump, 4 Off, 5 On, 6 On +
    jump). Watch for: farther first jumps that reach the target (J kind 3 lines, few re-sends), nearer tries that search
    near (E kind 3 path 1 with scur 1), no new false triggers.

- 8 Jan, Face trigger (test) v6, AF_LOG build only (aflog.c / aflog.h; design, NOT camera-tested; default build
  byte-identical to the Focus readout commit before it, payload end 0x90fbb4). Code a4d2a5e plus the review fix
  2666dfc. (Section rewritten 9 Jan: the first text described an earlier jump-plus-correction draft, not the code.)
  - Round 5 (v5) [log, owner's clips, developer/out/clips_20261231/facetrig_round5]: farther: the first jump plus one
    re-send (J kind 3) reached its target within 30 units in 0.16-0.24 s, in M+0 = 1, against the wobble; one re-send
    was always enough. But the target was only 30-40 % of the move: 65 % of a p1 computed from the mid-move d, so the
    jumps went 156-225 units of about 510-600. The correction J2 had no re-send and stalled after about 110 units, 60-74
    units short. Nearer: the cmp gate passed at once, but the search start reads a fresh cmp, which alternates 1 / 2
    with the wobble phase, so the search direction was a coin flip: right in 4 of 8 tries over rounds 4 + 5. A wrong way
    costs 1.0-1.3 s more and a large visible blur excursion down to lens 0. Nearer corrections sent in M+0 = 4 moved
    fully. Settled p1 was accurate to 31-79 units. One false trigger (clip 6, 7.16 s): raw d 34 / 34 / 35 / 34 against
    d_ref 31 (taken low) passed the 3-unit nearer band and forced a search, about 1.9 s of visible breathing.
  - Review of the round 4 / 5 logs [log]: the settled p1 is off by a median of about 100 lens units (28-226, and the sign
    changes between rounds), so no move may end on a model target: the camera's contrast AF must finish it. A lens_ref
    taken from a still (not a sharp) lens after a NOVA move poisons the next reference. 11 of 12 clips had a needless
    camera search in the still part (5 from W+0x26 reaching W+0x16, 4 from W+0x22 reaching W+0x14). A percent band
    fails at small d, and |A.x - B.x| drops 9 % on a 25 degree head roll.
  - Eye distance: d = max(|dx|, |dy|) + 3/8 min(|dx|, |dy|) of the two eye points (no square root, holds under a head
    roll); d < 10 = no sample. m = median of the last 5 d. p1 = lens_ref + 62700 x (m - dl) / (dl x m), the curve lens =
    a - 62700 / d through (lens_ref, dl), clamped to the lens limits. The eye midpoint moving more than d / 4 between two
    samples (another face) drops d_ref and restarts the median (ev 11, E kind 6); 1 s without a face drops d_ref (ev 6).
  - Reference (d_ref = mean raw d of a settled window, lens_ref = middle of its lens range). Settled window: M+0 1 or 4,
    lens range <= 100, m range <= 4 (5 below d 32 or in M+0 = 4). Taken once per window, with no NOVA move and no trigger
    building, on one of two paths: path 1 after a camera search that started while recording has ended (window at least
    300 ms, M+0 4 allowed); path 2 in M+0 = 1 after 1 s of still drift (2 s before the first such search) and no NOVA
    move in the last 1.5 s. A search start drops d_ref (ev 9), and so does a trigger.
  - Trigger: |p1 - lens_ref| > 80 lens units on every sample for 250 ms, same sign, no percent band (nearer E kind 1,
    farther 2; with the row Off ev 7 / 8, log only).
  - Move (row On, focus not MF), both directions by cmd 0x1f jumps: each sample with m, M+0 1 / 4 and the mode word
    0x2004 re-aims to lens + 85 % of (p1 - lens) (at most 1200 units). A new send goes out when the target moved more
    than 30 units from the last one (J kind 1), or the same target again while the lens is more than 30 from it and came
    less than 20 nearer since the last sample (J kind 3, the v5 re-send). The move ends (E kind 4) when |p1 - lens| < 40 on
    3 samples (path 1), after 1.2 s (2), at a camera search (3), or when the face is lost, another face appears or the row
    goes Off (5, review fix 2666dfc). W+0x26 = W+0x22 = 0 every lens frame during the move and 300 ms after; then nothing
    is held, so the camera's own wobble drift or search finishes on contrast.
  - Still-face guard (row On): while d_ref stands, |p1 - lens_ref| <= 80, no move runs and 2 s have passed since the
    record start, every lens frame with M+0 = 1: W+0x26 <= W+0x16 - 2 and W+0x22 <= W+0x14 - 2 (W+0x26 > W+0x16 starts a
    full search, W+0x22 >= W+0x14 returns 8 / 9). After 5 s of guarding it pauses 1 s (one camera search may start), then
    guards again.
  - Removed from v5: the nearer directed force, the cmp gate and ft_cmp, the E5 settle, the correction state machine and
    the ev 14 fallback. Row "Face trigger (test)" Off / On.
  - Guided test: 4 clips (1 Off, 2 On, 3 Off, 4 On), each SIT STILL 3 s and TALK to 15 s, 3 x LEAN IN 3 s / SIT BACK
    4 s, TURN HEAD 3 s, LOOK BACK 3 s, STOP REC (about 42 s).
  - Log AFLOG 18, header "AFLOG 18 facetrig6 clip n/4 ...". F record 12 bytes with guard flags (1 guard on, 2 a counter
    lowered, 4 move or hold) and p1; E record 12 bytes (kind 4 path = the move end, kind 5 path = the reference path); J
    record 9 bytes (kind 1 new target, 3 the same again).
  - Sizes: default payload end 0x90fbb4; AF_LOG test 0x918940, release 0x917140; .data unchanged (0x1fec).

- 9 Jan, Face trigger (test) v7, AF_LOG build only (aflog.c; design, NOT camera-tested; default build byte-identical,
  payload end 0x90fbb4; aflog.h unchanged).
  - Round 6 (v6) [log + owner's clips, developer/out/clips_20261231/facetrig_round6, AFLOG034..037 = clips 1 Off, 2 On,
    3 Off, 4 On]:

    | Item | Off (clips 1, 3) | On (clips 2, 4) |
    |---|---|---|
    | Lean in, video sharp after the cue | about 2.16 s | 1.20-1.44 s when NOVA acted |
    | Sit back, video sharp after the cue | 2.6-3.4 s | 1.68 s when NOVA acted |
    | NOVA acted (trigger from a reference) | - | 6 of 12 lean-in / sit-back segments |
    | Move end | - | E kind 4 path 1 every time, 130-250 units short in 5 of 5 moves from a good reference |
    | Finish after the move | - | the camera's drift, right direction, no search |
    | Wrong reference | - | 1: clip 2 at 23.81 s, path 1, lens 1200 at d 54, after a search ended on an unsharp hold |
    | Still part | no extra searches | no false triggers |
    | Head turn | - | clean, no action |

    Moves from a good reference (p1 at E kind 4, the lens within 40 of it / final lens of the segment): clip 2 lean 1 1878 / 2011, clip 4 lean 1
    1977 / 2136, lean 2 1834 / 2084, lean 3 1818 / 2048, sit back 3 1532 / 1288. The previous good reference predicted
    about 1780 at the wrong one (clip 2, 23.81 s); from it the next sit-back moved to 754 against a final 1313, 470 units
    the wrong way and worse than Off.
    Why only 6 of 12: no reference can be confirmed between NOVA's own move and the next cue. Path 2 needs 1.5 s without
    a NOVA move plus 1 s of still drift, so at least 2.5 s after E kind 4, which comes 1.7-1.9 s into the segment (lean
    in 3 s, sit back 4 s). A trigger also drops the reference.
    Guard (clip 4): it lowered a counter on every record from 10.51 to 11.55 s; its 1 s pause began at 11.55 s and a
    camera search started 0.12 s later (visible blur).
  - Path 3 reference after NOVA's own move: armed by E kind 4 path 1 or 2, up to 2 s after it. After the 300 ms hold,
    a window of at least 400 ms in M+0 1 or 4 with the lens range <= FT_LB3 and the m band as before gives the reference
    (E kind 5 path 3), without the 1.5 s no-move wait. The settled window now also restarts on every sample of a move or
    its hold. A search, a face loss or a midpoint jump disarms path 3.
    FT_LB3 = 80, not the 40 of the request: in the round 6 logs the 400 ms lens range after a move came under 40 only
    1.5-2.8 s after E kind 4 (after the next cue), so path 3 at 40 added no reference before a face move (replay below).
    Window end after E kind 4 (hold included) by band:

    | Move (clip, E kind 4) | next cue after | range <= 100 | <= 80 | <= 60 | <= 40 |
    |---|---|---|---|---|---|
    | 2, 16.77 s | 1.25 s | 0.72 s | 1.24 s | 1.32 s | 2.84 s |
    | 2, 27.17 s | 1.85 s | 1.16 s | 1.28 s | 1.28 s | 2.36 s |
    | 4, 16.71 s | 1.30 s | 0.88 s | 1.28 s | 1.96 s | 2.84 s |
    | 4, 23.87 s | 1.14 s | 0.84 s | 1.20 s | 1.48 s | 1.52 s |
    | 4, 30.91 s | 1.11 s | 0.84 s | 1.20 s | 1.52 s | 2.20 s |
    | 4, 33.79 s | 2.21 s | 0.72 s | 0.76 s | 1.16 s | 2.20 s |

    The steady drift runs about 17 units a 40 ms sample (about 170 in 400 ms), so 80 still rejects it. The path 3
    references at 80 in the replay landed within about 70 units of the segment's final lens (2028 / 2011, 1347 / 1313,
    2203 / 2136, 2067 / 2084, 2035 / 2048, 1267 / 1288).
  - Sanity check on every path: lens_ref / dl stay the last good reference (through triggers, searches and face loss;
    cleared only when recording stops). When a new reference would be taken, pg = p1 of the good reference at the
    current m. |new lens_ref - pg| > FT_REFX (250) refuses it while the good one is younger than 20 s (no good one yet or
    an older one: accepted). A refusal logs ev 12 and E kind 5 with path + 8 (9 / 10 / 11) and E p1 = pg; d_ref is set
    back to the good dl and the trigger baseline becomes pg, so a trigger needs the face to move 80 units of p1 from
    there, and the move then goes from the lens to p1 whatever the trigger's sign. The still-face guard stays off after a
    refusal until a reference is accepted, so the camera may search and repair an unsharp hold.
  - Aim FT_AIM 85 -> 100 %, 1.2 s cap kept. This changes the speed more than the end point: E kind 4 path 1 already ends
    within 40 of p1. The shortfall comes mostly from p1 itself [log]: consecutive good references give the curve
    constant B = (l2 - l1) x d1 x d2 / (d2 - d1) of 84 500 (44 / 1516 -> 60 / 2028), 84 900 (43 / 1515 -> 66 / 2203),
    86 900 (65 / 2067 -> 41 / 1284), 86 600 (62 / 2035 -> 40 / 1267) and 74 000 (39 / 1308 -> 65 / 2067), against FT_B
    62 700: the model target itself falls 130-250 short; it covers about 75 % of a move, about 150-200 units short on 600-780. FT_B not changed; about 80 000-
    85 000 is the candidate for the next round.
  - Guard pause: after 5 s of guarding, the 1 s pause starts only once the guard has lowered no counter for 500 ms; while
    it keeps lowering it keeps clamping, at the latest 15 s after the guard began it pauses anyway (a truly soft face).
  - Unchanged: trigger 80 units / 250 ms, 2-D d, midpoint reset, move end paths, contrast finish, guided test (4 clips
    Off / On / Off / On, same cues).
  - Desk replay of the reference rules on the round 6 F lines (scratch script; v6 lens motion and E kind 4 times from the
    log; in v6 mode the replay reproduces every logged E kind 5 (time within one sample, lens_ref, dl, path) and every
    trigger, row On and Off, in all four clips). Face onset = the first sample after the cue where the
    median of 5 d differs by 3 or more from the last 300 ms before the cue. Reference active at face onset, of 12 lean-in
    / sit-back segments:

    | Rules | On (clips 2, 4) | Off (clips 1, 3) | Refused |
    |---|---|---|---|
    | v6 | 6 | 6 | - |
    | v7, FT_LB3 40, FT_REFX 250 | 5 | 6 | 2 / 23.81, 3 / 22.59, 3 / 26.90, 4 / 46.98 |
    | v7 as built, FT_LB3 80, FT_REFX 250 | 10 (8 new, 2 kept after a refusal) | 6 (4 new, 2 kept) | 2 / 23.81, 3 / 22.59, 3 / 26.90, 4 / 29.07, 4 / 34.67, 4 / 46.98 |
    | v7, FT_LB3 80, FT_REFX 350 | 10 | 6 | 2 / 23.81, 3 / 26.90, 4 / 46.98 |

    On misses as built: clip 2 lean 2 and sit back 3. The clip 2 reference at 23.81 s is refused (lens 1200, pg 1933 from
    the path 3 reference 2028 / d 60 at 18.13 s); from the kept reference the sit-back trigger at 26.41 s aims at p1 1680
    (final 1313) in place of 754. The wrong references are far outside 250: clip 2 23.81 s (733), clip 3 26.90 s (474,
    lens 2014 at d 41 after a search overshoot), clip 4 46.98 s (lens 661 at d 38, after the last cue). At 250 three
    correct ones are also refused by 1-7 units: clip 3 22.59 s (257), clip 4 29.07 s (255), clip 4 34.67 s (251); each then
    keeps the older reference and its trigger baseline pg. The aim at the clip 2 sit-back re-aims with d: 1680 at the
    trigger, about 1466 at the settled d 39 (final 1313, v6 went to 754). FT_REFX 350 refuses only the three wrong ones. Limits: the
  - Built for round 7 (main checkout): FT_REFX 350 (250 refused three correct references by 1-7 units) and FT_B 80000 (round 6 pairs
    of good references gave 74000-86900; at 62700 the model covered about 75 % of a move). NOT camera-tested.
    lens motion is v6's (85 %); with v7 moves the E kind 4 times and the drift after them shift.
  - Log AFLOG 19, header "AFLOG 19 facetrig7 clip n/4 ...". Records unchanged in layout. New: ev 12 = new reference
    refused; E kind 5 path 3 = after NOVA's move, 9 / 10 / 11 = path 1 / 2 / 3 refused. Legend "... E kind dref d lref dl
    p1 sdir scur path(5: 1 search 2 drift 3 after move, +8 refused); ...".
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (GX80LDR_nova.BIN byte-identical); AF_LOG
    release 0x917340 (limit 0x918000, was 0x917140); test flavour 0x918940 (limit 0x919000, unchanged; payload file +368
    bytes); .data unchanged (0x1fec).
  - Owner test, unchanged: camera on a tripod, screen facing the owner, about 60 cm; AF mode Face/Eye Detection, focus
    lever AFC, AF Sensitivity 0, FHD 25p, Continuous AF on. NOVA menu > Focus > Guided face trigger = On, close the
    menu, then record the four clips as the big words say (1 Off, 2 On, 3 Off, 4 On). Watch for: E kind 5 path 3 lines
    after moves and a trigger in most On segments, no search right after a guard pause while the guard was still
    lowering. Refusals (path 9-11) of correct references by a few units are expected at FT_REFX 250 (FT_B too low); a
    refusal matters when |lens_ref - pg| is far above 250. FT_AIM 100 may end a move while the face still moves (p1 rose
    42-44 units a sample during the clip 2 lean, near the 40-unit end rule): compare d at E kind 4 with the settled d.
    Replay: no trigger in the still part or in the head turn with the v7 rules.

- 2 Jan 2027, Face AF (test) v8, AF_LOG build only (aflog.c / aflog.h; design, NOT camera-tested; default build
  byte-identical, payload end 0x90fbb4). Replaces the Face trigger v7 logic.
  - Round 7 (v7) [owner's clips, developer/out/clips_20261231/facetrig_round7, AFLOG040..043 = clips 1 Off, 2 On, 3 Off,
    4 On]: no net gain. The eye distance gave the direction of a move right in 12 of 12 segments but not its size
    (0.44x-1.69x of the lens move). The visible failures were big excursions: needless still-face searches, wrong-way
    searches, searches after a face loss and NOVA's own jumps on head turns. After two independent advisor reviews v8
    drops absolute lens targets, lens references, the sanity check and the 80-unit / 250 ms trigger. Kept: m (median of
    5 of the 2-D d), the midpoint jump reset, face present / lost.
  - Row "Face AF (test)" (was Face trigger): Off / Hold / Hold + follow. Off computes and logs everything and writes
    nothing. Row "Guided face AF" (was Guided face trigger).
  - Baseline b: m when it first exists; while |m - b| < 3 it follows m by 1/32 of the difference a sample, so a drift
    below about 2.5 units a second is followed and a lean is not.
  - Hold, still clamps: every lens frame with M+0 = 1, while a baseline stands, no move, no follow, no re-arm wait and
    2 s after the record start: W+0x22 <= W+0x14 - 2 always; W+0x26 <= W+0x16 - 2 for at most 3 s while the counter
    stays at or above W+0x16 - 2, then free until a search starts or the counter drops by itself, then armed again.
    Writes only while W+0x14 / W+0x16 are > 2 and < 250.
  - Face loss: the clamps stay for 1.5 s without a face sample, then the hold ends (E kind 5) and a re-arm wait starts
    (the next face gets its baseline, then the clamps wait for a camera search after it or 3 s).
  - Head-turn gate, before the move rule: the eye midpoint moves sideways by more than d / 2 (d of the earlier sample;
    the request said d / 8, see the video replay below) against the sample 8 samples (about 300 ms) earlier while m
    shrinks (or grows while a turn hold stands: looking back). It saves the
    baseline and holds 1 s after the last such sample, then while m stays between the saved baseline - 1/5 and + 2, at
    most 4 s. During the turn hold the baseline is the saved one, no release, no follow, the clamps stay. The lower
    bound keeps a misfire on a sit-back from holding a face that needs refocus; round 7 gives no clean split (m fell
    10 / 10 / 12 / 27 % in the four TURN segments, 17-39 % in the twelve sit-backs), so 1/5 keeps three of four turns
    held and lets all sit-backs but one small one (17 %) out. A midpoint jump during a turn hold restarts only the
    median (the camera's eye points jumped in 2 of 4 round 7 turns, E kind 6 at clip 2 38.09 s and clip 4 37.38 s).
  - Move: |m - b| >= 3 releases the clamps at once and starts a re-arm wait. Settled when m stays within 1 of an anchor
    for 300 ms (b = m, E kind 3). The clamps come back once a camera search that started after the release has ended,
    or 3 s after the settle (FT_REARM), or at the settle when m stayed within 4 (FT_SMALL) of the last armed baseline
    through the whole wait (not after a face loss or a midpoint jump until the next re-arm). Without the re-arm wait the clamps would come back while the lens
    still sits at the old distance and block the search that refocuses; without FT_SMALL talking releases the hold
    most of the still part (replay below). In Hold NOVA never moves the lens.
  - Follow (Hold + follow): during a move, no turn hold, M+0 != 3 and mode word 0x2004, when m differs from d_prev in
    the move's direction: step = 40000 x (m - d_prev) / (d_prev x m) (50 % of FT_B 80000 x (1 / d_prev - 1 / m); larger
    d = nearer = higher lens), at most +-60, target = lens + step within the lens limits, cmd 0x1f (rk_jump_afc). d_prev
    starts at the baseline and moves only on an accepted send, so a refused step goes out again with the next sample.
    While following W+0x26 = W+0x22 = 0 every lens frame. The follow stops at the settle, a search, a turn, a face loss
    or a row change (E kind 7); Hold re-arms as after any move. Not the 1 s of the request: the follow leaves W+0x26 at
    0, the counter rises about 25 a second (round 7 clip 3: 0 -> 50 from 6.99 to 8.95 s), so a finishing search needs
    about 2 s; clamps back after 1 s would pin it at 48 until the 3 s cap, about 5 s with no search after a follow
    that covers 30-50 % of the move.
  - Next step, not built: big-miss rescue.
  - Log AFLOG 20, header "AFLOG 20 faceaf8 clip n/3 mode ...". F (12 bytes): dt d(median) base w26 w22 M ev lens s6cd
    flags midx; flags 1 still clamps armed (with the row Off: what Hold would clamp), 2 a counter was lowered, 4
    face-loss hold, 8 turn hold, 16 following; midx = eye midpoint x (added so the turn gate can be replayed; round 7 F
    lines had no midpoint). E (8 bytes): kind d base lens sdir scur; kinds 1 search start, 2 search end, 3 baseline set,
    4 turn, 5 face lost, 6 follow start, 7 follow stop, 8 midpoint jump. J (6 bytes): target lens flags, one a follow
    step (255 = gate closed, 8 = refused). Log buffer 0x4000 -> 0x4600 (round 7 clip 1 wrote 14.9 KB of 16 KB).
  - Guided test, 3 clips (1 Off, 2 Hold, 3 Hold + follow, about 41 s each): SIT STILL 3 s, TALK 12 s, 2 x (LEAN IN 3 s,
    SIT BACK 4 s), TURN HEAD 3 s, LOOK BACK 3 s, LOOK BEHIND 3 s (head fully away, face lost; toast "Turn away and count
    to 3"), LOOK BACK 3 s, STOP REC. "LOOK AWAY" / "FACE AWAY" need a Y, which the big font does not have.
  - Desk replay on the round 7 F lines (scratch script, raw d from the log, v8 Hold rules without the turn gate):
    - Still part: clip 3 (Off) search at 8.95 s came from W+0x26 (51 > W+0x16 50; W+0x22 14 < W+0x14 18). W+0x26 rose
      one a frame from 6.99 s and reached 48 at 8.83 s; the hold was armed, so the clamp holds it at 48: the search is
      delayed, possibly prevented. If the contrast stayed low, the 3 s cap frees it at about 11.9 s (TALK runs to
      15 s). Clip 2's search at 3.41 s (TALK) is held the same way.
    - No search after a real lean / sit-back would have been blocked: all 10 such searches in the four clips start
      while the clamps are released. With FT_SMALL but without the excursion rule two would have been (clip 1 22.29 s,
      the refocus after the first sit-back, lens 2042 -> 1885; clip 2 35.89 s).
    - Still part (2-15 s) armed: clip 1 only 104 / 325 samples (talking moved m by 3-8), clip 2 295, clip 3 311, clip 4
      325. In clip 1's TALK part Follow would have sent 20 steps (sum -83 units); clips 2-4: 2, 1, 0.
    - Head-turn gate: round 7 F lines have no midpoint, so the gate was replayed on the videos (P1090781..784 = clips
      1-4): face detector (insightface det_10g, 5 points) every second frame (12.5 a second), median of 3, lag 4
      samples (320 ms), shrink at least one log unit. Largest sideways move over d of the earlier sample, with m
      shrinking: TURN 0.71 / 0.99 / 0.59 / 0.82; sit-backs 0.14-0.49 except clip 2 BACK3 1.27 (the owner also moved
      about a third of the frame sideways); TALK up to 0.49. At d / 8 the gate fires in all 12 sit-backs and in TALK
      in 3 clips; at d / 2 in all 4 turns, 1 of 12 sit-backs (clip 2 BACK3), no lean, no TALK, and in the first 3 s
      of 3 clips (settling after the record press; no clamps before 2 s). So d / 2 is built. The owner's TURN HEAD
      went to a full profile (video eye distance 114 -> 17 px): the camera lost the face in 3 of 4 turns, so in
      practice the turn hold covers 1 s plus the 1.5 s face-loss hold. The camera's eye points may behave differently
      from the video detector; round 8 logs midx to check. The d part: m fell 3-8 below the baseline in all four TURN
      segments, so without the gate the move rule releases there and Follow would send 86-230 units farther.
    - Follow direction (steps summed per segment, no lens feedback): 23 of 24 lean / sit-back segments in the right
      direction; clip 1 second sit-back +23 (small move). The sums are 116-361 units against lens changes of 300-870:
      about 30-50 %, as meant (contrast finishes). Single steps against the segment's direction (0-3 a segment) come
      from the previous cue's late movement.
  - Sizes (agent worktree tree, size check only): default payload end 0x90fbb4 (GX80LDR_nova.BIN byte-identical);
    AF_LOG release 0x917740 (limit 0x918000), test 0x918d40 (limit 0x919000); .data unchanged (0x1fec).
  - Default-build estimate for Hold alone (no logger, no follow; ft_frame compiled alone with the build flags): about
    1.24 KB code + 86 bytes bss with the turn gate, about 1.0 KB + 53 bytes without it; plus the row, its texts in the
    language files, and the lens-task hook kept in while the row is on (feat.c rack_hook removes it when Rack focus is
    off). Against about 1.1 KB free that does not fit with the gate. Separate blocker: a new menu row needs .data, which
    is 20 bytes under its 8 KiB slot.
  - Owner test: camera on a tripod, screen facing the owner, about 60 cm; AF mode Face/Eye Detection, focus lever AFC,
    AF Sensitivity 0, FHD 25p, Continuous AF on. NOVA menu > Focus > Guided face AF = On, close the menu, then record
    the three clips as the big words say. Watch for: no search in the still part of clips 2 / 3 (flag 1 on, flag 2
    when the clamp acts), searches still allowed after LEAN IN / SIT BACK, E kind 4 at TURN HEAD and none during LEAN
    IN / SIT BACK, the clamps held through short dropouts and released 1.5 s into LOOK BEHIND, J lines mostly during
    lean / sit-back in clip 3 (talking with a lot of head movement also moves m 3 or more: expect some in TALK).

## Focus limiter (2 Jan 2027, default build, camera-tested 2 Jan: holds in AFC, Never and After 2 s)

**Camera test result and changes after the desk study (2 Jan 2027, rc38..rc42).** The desk-study text below still
describes the search clamp; these changes replace parts of it:

1. Gate: `p_recording()` instead of the mode word 0x1dfd190 == 0x2004. That word is 0x2004 only in some AF area modes
   (owner: 49-area and Face/Eye gave "not recording").
2. The hook was undone at start: `boot_pump` runs `rack_tick` (hook installed) before `feat_boot_apply`, whose
   `rack_unstale` took NOVA's own live branch for a stale one and restored the stock bytes while `rk_hooked` stayed 1
   (lens-task counter stuck at 8..15 calls). `rack_unstale` / `afp_unstale` now skip this session's own hooks, and
   `rack_tick` reinstalls when the site shows the stock bytes.
3. Window centre = the ANCHOR, the lens where focus last settled (M+0 leaves 3 for 1 / 4 / 6), not the start of each
   search, so a chain of searches no longer walks out one window at a time.
4. Row *Limiter release* (NOVA.CFG `focus_release`): After 2 s (default; the give-back is 2 s, was 0.7 s; the anchor moves
   with each search end) / Never (no give-back; the anchor is set once per recording or half-press).
5. Between searches (M+0 = 1 monitor wobble, or 6) the lens followed freely and walked out of the window. Now, outside
   the anchor window, each lens frame sends a plain move to the edge (S+0x6cd = 1, S+0x6d8 = edge), as the face AF
   jumps did. After 2 s: for 2 s, then the anchor is dropped. Never: always. Owner: "it now works".
6. Refocus = shutter half-press only (raw key bit 0x01, NOVA's task -> `fl_half`): the anchor is cleared, the limiter
   stands aside while it is held, and the lens where the half-press ends is the new anchor. The AF request words
   G+0x628 / 0x62c are NOT a half-press / touch signal: they are set in plain AFC searches too (the Never anchor moved
   to the wall without a half-press). Touch AF does not reset the window.
7. Focus readout shows the window edges (cyan while a search is held, grey = the window a search would get).
8. Tag column: it first shows once its SIZE has been quiet for 0.8 s (was: its text, which the AF marker changes all the
   time, so the AF row never showed on its own). The HUD is also wanted while Focus readout or Focus limiter is on.

Row *Focus limiter* in the Focus page after *Focus readout*: Off / Narrow / Medium / Wide (default Off). NOVA.CFG key
`focus_limit` (0..3). AF-RESEARCH row 8. Code: `src/feat.c` `fl_frame` (lens task, in `rack_lens_tick`) and the hook
management in `rack_tick`.

**Desk study (reads only, program image base 0x20000).** S = 0x1df5840, G = 0x20babbc, M = 0x1d8fb4c.

- Search set-up, in the pass that enters M+0 = 3: 0x27d93c(4) sets S+0 (1 = nearer, else farther); 0x27da1e(4)
  writes the start S+0x24 (lens G+0x192 minus S+0 x step S+4, clamped to S+0x0c..S+0x0e) and the end: S+0 == 1 ->
  S+0x26 = S+0x0e, S+0x28 = 0x7fff; else S+0x26 = S+0x0c, S+0x28 = 0x8000 (0x27dd1c..0x27dd38). Then 0x277f20 (called
  right after, 0x27f262 / 0x27f308) checks |S+0x26 - S+0x24| / S+4 against [0x50ab8] = 4 (short range / start at an end).
  Restart 0x27f078..0x27f088: S+0 = S+1 = r6, S+0x24 = S+0x0c, S+0x26 = S+0x0e (the whole range again).
- The climb is S+0x6cd = 2 with S+0x6d8 = S+0x26 (0x167a68, 0x1686f6, 0x169138). The dispatcher 0x27444a case 2
  (0x2744de) sends cmd 0x20 with speed S+6 (G+0x3f8). Its target G+0x3f0 is S+0x6d8 only when the W mode byte
  0x1dfd1dc == 6 (plus G+0x93c / lens id 0x4ec); otherwise G+0x3f0 = 0x7fff / 0x8000 by S+0 = the lens end. The cmd 0x20
  packet (0x273fca) carries G+0x3f0 and G+0x3f8; G+0x3ee is not sent. The AF logs (aflogs_all_0101) show W mode 0, 1, 2
  and 4, never 6, so in video the climb is a run toward the lens end that lasts until the AF code sends something else.
- The video search step (0x169412..0x169510) measures the steps left to S+0x26 (|S+0x26 - G+0x194| / S+4). With fewer
  than fp (= [0x50ab8] = 4 in the usual arm) it enters the end phase: S+0x6a1 = 2, speed level 3 (0x277acc(3)), S+0x6cd =
  2, still cmd 0x20 to the lens end (0x1694e8..0x16950c; stills twin 0x2810b6..0x281164). In S+0x6a1 = 2 this step does
  nothing more (0x16943a). How the end phase ends was not traced: candidates are the lens status bits 0x202bc64 bits 8 /
  9 / 13 (0x287652 / 0x287682 / 0x28765e) read at 0x1686ca / 0x168702, and the end flag G+0x4d1. **A clamp of S+0x26
  alone therefore only moves the start of the end phase; the lens would still run to the lens end.**
- S+0x28 is a stop position: 0x1693d8 stops the search (outcome M+0x17 = 3: S+0x210++, the next set-up searches the
  other way, 0x27d93c case 4 with S+0x210 != 0: S+0 = -S+1) when S+0 x G+0x194 > S+0 x S+0x28. That test runs only while
  G+0x3b4 != 0, G+0x6bc bit 0 is clear and 0x2808d4() - S+0x6f0 < S+0x6bc. G+0x3b4 is not logged, so whether it acts in
  video is open. The only other S+0x28 reader found is the set-up itself.
- Every AF lens command of S+0x6cd goes out through 0x27444a, whose only caller is the tail branch at 0x275416, which is
  NOVA's lens hook (Rack focus). So the hook runs before every send, in the same pass.

**What NOVA does** (only while recording: mode word 0x1dfd190 == 0x2004; not in MF: 0x1d8fbb0 != 3; lens limits valid as
for Focus readout; M+0 in 0 / 3 / 4):

- Window: when M+0 becomes 3 from 1 / 4 / 6, centre G+0x192, half width = (S+0x0e - S+0x0c) x 12 / 18 / 26 / 64 (Narrow /
  Medium / Wide: about 40 / 55 / 80 % of the range; kit lens 0..5674: +-1064 / +-1596 / +-2305), at least 4 x S+4, cut to
  S+0x0c..S+0x0e. It stays through restarts (M+0 = 0) and the hold (M+0 = 4). Why these sizes: a lean-in / sit-back at
  60 cm is 300-900 units and a video search overshoots the peak by 420-800 (rc7log), so the window has to hold the move
  plus the overshoot for the climb to pass the peak and see it.
- Every lens frame of a window: S+0x24 and S+0x26 are clamped into the window, S+0x28 = the window edge in the search
  direction S+0 (the camera's own stop test), S+0x6d8 of a plain move (S+0x6cd = 1) is clamped.
- While M+0 = 3 and S+0x6cd = 2: once the lens G+0x4e6 reaches the edge, each such pass becomes a plain move to the edge
  (S+0x6cd = 1, S+0x6d8 = edge). A change of S+0 (the camera turned the search round) ends the parked state. If M+0 is
  still 3 0.7 s later, NOVA puts S+0x26 / S+0x28 back to the lens end (S+0x0e / 0x7fff or S+0x0c / 0x8000), gives cmd
  0x20 back (S+0x6cd = 2, S+0x6d8 = the lens end, only if it still holds NOVA's move) and leaves that search alone: the
  lens then runs to the lens end as stock. No state is held longer than that, so a search cannot get stuck because of
  NOVA.
- What ends a search in the end phase: each video search step calls the area picker 0x27fbe6 (0x16934a, result in
  M+0x17; stills twin 0x28102e). It returns non-zero when the summed weight of areas with a peak passes its gate (the
  AF Near study, gate 0x50ada). So a search whose peak lies inside the window (climb passed it) ends on its own, at or
  before the edge. With no peak in the window nothing in that step ends it (S+0x6a1 = 2, and the S+0x28 test only with
  G+0x3b4 != 0): the stock end phase waits for the lens end (lens status bits, not traced further), and NOVA's 0.7 s
  give-back applies. In that case the result is the stock hunt plus a 0.7 s pause at the edge.
- The window is re-centred at each new search (from M+0 = 1 / 4 / 6), so repeated failed searches can still walk
  toward an end, one window at a time.
- Off: nothing is written. The lens hook is installed while the row is not Off (and removed when it goes Off, unless
  Rack focus installed it). Writes: S+0x24, S+0x26, S+0x28, S+0x6cd, S+0x6d8 only (AF engine RAM, no settings).

**Risks / open:** whether the area picker registers a peak while the lens is parked at the edge (the peak has to be
passed first; with a peak close to the edge the climb may stop before the contrast falls); the camera's own stop test
needs G+0x3b4 != 0 (not logged); with no peak in the window the search ends as stock after a 0.7 s pause; W mode 6 cases (the clamped S+0x6d8 = S+0x26 is then the real target:
a clean stop); stills / AFS are not touched (mode word).

**AF row (tag column):** while the row is not Off the AF row shows "Lim N" / "Lim M" / "Lim W" after the Focus
readout bar and AF Far / Near text, also when those are off (the row then shows only because of the limiter). The Lim
text is amber, held 0.6 s, after a lens frame in which NOVA changed a value of a running search (M+0 = 3). It is the
last text in the row, so a narrow column cuts it first (g_textb_fit). No window marks on the readout bar (left out:
more than about 60 bytes). Marker bytes in the row text: \x03 white, \x04 amber (feat.c fl_tag, feat_draw_tags).

**Room:** .data was full in the AF_LOG build (20 bytes). Moved to .rodata on the G80 (macro `G80_RO`, menu.h): the
read-only rows `ask_copy`, `ask_upd` (pages.c), `vl_confirm`, `lut_op_item` (menu.c), 4 x 52 bytes. The s9menu glyph
buffer `gbuf` (3072 bytes, written before each read) moved from .bss to `.g80hi` on the G80. GX80 build byte-identical.

## Peaking in AF (2 Jan 2027, default build, camera-tested 2 Jan: peaking shows in AF)

Row *Peaking in AF* in the Focus page after *Focus limiter*: Off / On (default Off). NOVA.CFG key `peak_af`. Code:
`src/feat.c` `pk_tick` (NOVA's task, every ovl tick).

**Desk study (separate read-only study, summary; program image base 0x20000):**

- The camera's Peaking setting is the byte 0x1f8b22a (3 = On), level at +0x303, colour at +0x304. These are
  flash-saved settings: NOVA never writes them, nor 0x4018a..0x4018c.
- The display consumers keep the peaking level only if 0x18c498 (byte 0x20bd3fa == 1: the MF category) says so, or
  while the word 0x20bd40c != 0. That word is most likely the AF+MF ring-activity flag: message 0x44 sets it, message
  0x45 clears it and the key handler clears it at 0x18bf06 (str to 0x20bd30c + 0x100). Its only readers are the three
  peaking gates below.
- Gates (bytes checked in g80_decrypted/program.plaintext.bin): 0x199e66 `beq` (03 d0) and 0x19a06c `beq` (03 d0),
  each after `ldr r0, [r4, #0x6c]; cbnz; cmp r5, #1`; 0x1a4278 `beq` (00 d0) after `ldr.w r0, [r4, #0x100]; cmp r0, #0`
  (returns 0 when the word is 0).

**What NOVA does while On:** (A) writes the word 0x20bd40c = 1 on every tick (and 0 once when the row goes Off); (B)
patches the three gates: 0x199e66 and 0x19a06c 03 d0 -> 03 e0 (beq -> b), 0x1a4278 00 d0 -> 00 bf (beq -> nop), through
p_code_patch (journal, D-cache clean, I-cache invalidate). Only the second byte changes, so each patch is one store.
When Off, every site that holds NOVA's bytes gets its original bytes back (also at start: a patch an earlier session
left). A site that holds neither form is skipped and one note says "Peaking in AF: camera code differs". Both A and B are
in the build so that one camera test covers both.

- The camera's Peaking must be On in the camera menu. With Peaking Off nothing shows, because the level and colour come
  from that setting.
- Open risk: if movie live view goes through consumer 0x263832 (a different gate, byte 0x208da18), neither A nor B
  reaches it. The camera test will show this.
- A separate block at byte 0x20bd428 (+0x11c) serves some outputs (possibly HDMI); not handled.
- A is written from NOVA's task about every 30 ms; the key handler may clear the word in between (a short flicker is
  possible with A alone; B does not depend on it).

## Known issues (open)

- **HDMI standby crop view in Full Sensor**: see "Picture shape on LCD / HDMI / EVF".

- **EV/ISO readout flashes yellow/red while the back wheel turns** (FIXED 21 Dec, 3ac307f: torn sprite read, see Roadmap; kept for history) (seen 19 Dec; also on build 7577696, so older than
  the frame guide work; more often with frame guides on). Yellow/red are the camera's own exposure-popup colours
  (value changing / out of range). Tried without effect: the readout on top of native UI pixels (`force`), and kept
  visible during the firmware's message state. Likely the camera draws that popup on an overlay plane above the UI
  plane (A/B/C, see "Frame guides on the G80"), which NOVA cannot cover from the UI plane. Next: find which plane
  carries it and mask it in `disp_vis_hook` while the readout shows, or move the readout.

## Not possible

| Item | Why |
|---|---|
| Cinelike D / V in Photo Style (row hidden) | The G80 already has Cinelike D / V built in, and NOVA's rewrite would hit G80 firmware data. |
| Lumix grain type | On the G80, grain never passes through the blend call that Lumix grain replaces, so the G80 offers Rough grain only. A new hook point might work (2–4 h, uncertain). |

## Upstream pull requests reviewed (2026-12-14)

| PR | Use for the G80 |
|---|---|
| #33 Favourites + Live LUT scroll fix | Scroll fix taken. Its camera-style crash fix was already here. Favourites: optional feature, not taken. |
| #29 UI and features (C-Log 1, Sim ND, LUT categories…) | Large and GX85 v1.3-specific in places. Not taken yet. |
| #18, #20 Open gate on the GX85 | Reference for porting Open gate after the G80 sensor tables are found. |
| #11, #8, #7, #12, #16 | Installer, languages, docs. Not about the G80. |

## Beta install (path B: G80 in the installer app)

Goal: a beta tester installs without the command line, and no copyright-sensitive file is shared. Two tiers of
shareability: (1) the NOVA payload is the team's own code, freely shared; (2) Panasonic's official G80 firmware the
tester downloads themselves. The G80 AES content key is now built into the installer (`gx80inst/_modelkeys.py`,
MC361), a deliberate decision (14 Dec): the key is recoverable from any G80 over USB and upstream already ships the
GX80 key the same way, so a tester needs no separate code — they supply only Panasonic's own file.

| Phase | What | State |
|---|---|---|
| 1. Per-model key from a local file | A firmware profile with an `aes5` block builds packages with a content key. The G80 key is now built in (`_modelkeys.py`); other models can still supply a local `*.key`. Every later camera (TZ90/GX7/GF7) reuses this seam. | Done |
| 2. G80 firmware profile in targets.json | The G80 (MC361, v1.6) profile: version word, identity, packages (`key`, `loader6`), routes, settings/battery/block addresses. Block SHAs captured from live reads. | Done |
| 3. G80 install flow | The G80 writes the project pubkey into RAM at the update prompt in normal mode. The RAM-key apply locates the official key at either boot-layout offset (0x1ce/0x2ce). | Done, verified on a G80 (15 Dec) |
| 4. Uninstall / recovery | Back-to-Panasonic path (restore package). | Done, verified on a G80: a full install → boot → remove → stock cycle ran 15 Dec. Pull the card to disable instantly (no flash). |

G80 key: the MC361 content key is intentionally built into `_modelkeys.py` (14 Dec decision). The 32-hex strings in
targets.json are firmware SHA-256 hashes, not keys. See `installer/project/keys/README.md`.

## Open gate quality check (19 Dec)

Tripod, static scene, f/2, ISO 800, 1/30, 15 mm, 10 s per mode. Each clip is averaged over 60 frames (noise), aligned
to stock 4K 30p (SIFT), and the 4K frame is blurred until it best matches (SSIM). "Detail" = share of 4K's linear
detail on the same subject; the method's spread is about ±0.06 (stock 4K 24p scored 0.92).

| Mode | Bitrate | View (sensor W × H) | Detail vs 4K |
|---|---|---|---|
| 4K 30p / 24p stock | 94 Mbps | 90 % × 67 % | 1.00 / 0.92 |
| FHD 30p 20M / 60p 28M | 20 / 28 Mbps | 100 % × 75 % | 0.36 |
| Full Sensor 2.3K 30p | 94 Mbps | 100 % × 100 % | 0.42 |
| Crop 1.11x 4:3 24p | 94 Mbps | 90 % × 90 % | 0.98 |
| Crop 1.21x 3:2 30p | 94 Mbps | 83 % × 73 % | 0.92 |

- Crop modes keep 4K detail and add height: clearly useful.
- Full Sensor 2.3K: about 17 % more linear detail than FHD, at 42 % of 4K, with the widest view. FHD class, not 4K.
- Panning (single frames, rough): all modes keep 72–77 % of their static detail; no open-gate-specific artefacts.
- 4K bitrate is fixed at Camera on the G80 (feat.c br_apply, not ported).

### Native playback: true 1:1 (nat 987), 1 Jan

- Camera test (natfix1 ffaae157, nat=987, tag N3db, P1090679): records fine; file is exactly 2296x1722 (SPS crop of a
  2304x1728 coded frame), plays clean on the PC. On the camera the clip plays, but its lower half (second decoder
  core's stripe) sits wrong: shifted, colours off, a purple noise band.
- File compare [file]: the recorder writes 2296x1722 into tkhd, avc1 and the PANA size after the rate byte
  (`08 f8 06 ba`); 2304x1728 clips carry 2304x1728 there. PANA stripe table (+0xa990) identical: 2 stripes of 54 MB rows.
- natfix2 (62d01f82): the player gets the coded size: track record +0x11c and decode filter format (+0x3c/+0x40)
  2296x1722 -> 2304x1728, playback only. Reasoning [inferred]: player places the second stripe at 1722/2 = 861 rows
  (chroma 430.5) instead of 864. File untouched: PC shows exactly 2296x1722; the camera screen shows the coded frame
  (8 columns / 6 rows of encoder padding more). NOT camera-tested.
- natfix2 camera round (1 Jan, nat=987): 24p (P1090679) clean, 25p (P1090682) plays, 30p (P1090683, 2296x1722,
  marked 48 00) shows the toast; 2304x1728 30p (P1090677) plays with the same fix. File compare 683 vs 677 [file]:
  stts 3003, ctts, elst (3003), mdhd 90000, PANA rate byte 0x41, stripe table, SPS/PPS all the same apart from size,
  SPS crop and timing; maker-note size code tag 0x9d = 5 in 683 (nat 987 has no bit 32) vs 0x0c in 677 (nat 47).
  682 (25p) has 5 too and plays, so the tag alone does not explain it. Not decidable from files.
- natfix3 probe (XCF -DNATFIX_LOG=1, 72edd715): A:\NF<entry><snap>.LOG at 5 s / 11 s of each playback entry:
  P track record +0x11c..+0x148 before the fix + which changes acted (1 class/timing, 2 size), F format scan / width /
  height / rate before the fix (+ which changes), U time check count + step + first / last 8 (picture time, the word
  the check loads, kind | this+0x15c << 8), E decode filter error reports 0xe7b13c. Lean build without it: 5e9c85be.

- natfix3 round (1 Jan, nt_round24): all three played, P1090683 (true 1:1 30p) included, in one playback entry
  (browsing): `P3` (class and size fix acted), `F4` (rate 2997 replaced), steps seen 0xe10 (25p), 0xbbb (30p), 0xea6
  (24p), `E0000`. [camera]
- Why natfix2 toasted and natfix3 not [source + disasm]: natfix2's nf_ts took (this, time) only; the third register
  natfix3's stub passes is not read by the lean code, so natfix2 had no register fault. The one order-dependent
  value is the picture step: it was global and outlived the clip, so the format of the next clip got
  9000000 / old step as rate (natfix2 round: 25p P1090682 played, then 30p P1090683 recorded and opened fresh ->
  frame duration 3600 until the first picture). Not proven as the cause: natfix1's 2304x1728 30p (P1090677) played
  after a 25p clip the same way. [inferred]
- natfix4 (lean `1c9d8b22`, with log `77c5200d` via -DNATFIX_LOG=1): the step is per clip: cleared when a Native clip
  is opened (0xf906b0) and when another decode filter takes a Native format; before the clip's first picture the rate
  is 2400 (frame duration 3750, the longest Native step, at or above 25p 3600 / 30p 3003, the direction that passed in
  every round). NOT camera-tested.

### FHD row: Standard / Oversampled (issue #13 F4, 1 Jan, camera-tested 25p + 24p)

Owner decision 1 Jan: the oversampled FHD probe becomes a menu row in the default build. Video > Recording quality >
`FHD`: Standard / Oversampled (`osf_on`, NOVA.CFG `fhd_os` 0 / 1, default 0). The `OSFHD_PROBE` compile switch and the
NOVA.CFG key `osfhd` are removed; an old `osfhd=` line is ignored and dropped at the next save.

Oversampled is the probe's `osfhd=1` form: the raw size picker stays in its FHD branch and takes the 4592x2584 window
of a full-resolution readout, scaled 2.39x down to 1920x1080. The encoder is the stock FHD one.

| Rec Quality | Words (opengate.c) | Readout | Status |
|---|---|---|---|
| FHD 24p (qid 0x35) | `P_OSF`: record row 0x6f8440 and standby row 0x6f81d4, LVM 28 -> 24 | sensor mode 9, 285 Mpx/s; live view uses it too | NOT camera-tested (the owner's camera runs at 50 Hz) |
| FHD 25p (qid 0x15) | `P_OSF25W`: record row 0x6f8544, LVM 27 -> 35 | sensor mode 10, 297 Mpx/s; standby row shared with 50p stays stock, so live view changes readout at record start | camera-tested 31 Dec with the probe (P1090651, 300 frames clean, finer detail, framing close to the stock clip P1090602) |
| FHD 30p (qid 0x14) | none | stock | not offered: the 4592x2584 window needs LVM 34 (356 Mpx/s), which glitched in 4K on 24 Dec |
| FHD 50p / 60p | none | stock | never touched |

The probe's narrower forms (`osfhd=2`: 4128x2322, `osfhd=3`: 3840x2160, rows `P_OSF25` / `P_OSF30`) are not in the
build. `osfhd=3` at 25p was clean on the camera with a tighter view. A 30p form with one of them (LVM 26 -> 22, 1.11x
or 1.2x tighter view, 287 / 249 Mpx/s) was never camera-tested; it is the way to a 30p choice if wanted.

Rules: in only while Rec Quality is FHD 24p or 25p MP4 and Open Gate is Off, no 4K Photo, E-Stabilization off. A
Hidden quality has another quality id and stays stock. Stock check before the words go in (refused: the row goes back
to Standard with the note "FHD: camera tables not as expected, not changed"), only NOVA's own words go back, nothing
changes while recording. Notes "FHD oversampled on / off" at each change; the menu row says what it waits for. No tag
in live view.

Presets: row `FHD` (bit 18, int 49 of the `preN=` line; older lines leave it off), applied after Rec Quality.

Size: release `_end` 0x910bb4 / payload 0x90ebb4 (limit 0x910000; rc1 was 0x9107b4 / 0x90e7b4). The test flavour is
over the limit now (payload 0x9103b4; rc1 0x90fdb4).

Camera test: FHD 25p and 24p, Standard against Oversampled: framing, detail on a fine pattern, record start (25p: the
view changes readout), 45 s clips from a cold boot, playback in the camera; FHD 30p / 50p must stay unchanged; Open
Gate, 4K Photo and E-Stabilization must take it out; a preset with the FHD row.

### Hidden quality playback (desk study + probe `HQ_PB`, 1 Jan; fix in the default build, camera-tested 1 Jan with "Ready to play in camera")

**SOLVED 1 Jan 2027 (default build):** the PANA header `91 xx` -> `48 00` after the muxer repair is enough; the tag stays as recorded (round 2, hqpb=1: stock 60p control P1090712 and Hidden 60p / 30p / 24p ALL-I P1090713-715 all play, smooth; round 1: 60p ALL-I P1090705/706 at ~190 Mbps and 30p ~95M P1090707 play, 707 slightly choppy with motion). Row removed from "Not possible".

Goal: clips recorded in a Hidden quality play in the camera. The row under "Not possible" says "LPCM audio fails the
camera's playback check, ALL-I clips without audio crash the decoder". That row came in with the first status file
(14 Dec, d8f7d3a); the repo holds no test record, clip or log for it, and it predates the Native playback work.

Test clip: `developer/out/clips_20261231/nt_round28/P1090703.MP4` (Hidden FHD 60p ALL-I, camera-recorded, repaired by
`fix_fhd`: box tree consistent) against P1090701 (stock FHD 25p, plays) and the open gate clips.

| Point | P1090703 (Hidden) | Clips that play | Tag |
|---|---|---|---|
| `PANA` box + 8 | `91 11` | `44 00` (stock FHD), `48 00` (4K and marked open gate) | [data] |
| `PANA` layout | long (`10` at + 10, offsets 0x78 / 0x407c, box 0x1fff8), as 4K and open gate | stock FHD: short | [data] |
| Tag record | `02 'AM' 00` | `03 'FHD'`, `03 'Q23'`, `03 'QSD'` | [data] |
| Video word | `32 72` (rate 7 = 59.94, 16:9) | `32 32` (25p) | [data] |
| Audio word | `22 4e` (2 = LPCM) | `12 45` (1 = AAC) | [data] + [disasm] writer `0xfd146c` |
| Audio sample entry | `twos` 48 kHz, 2 channels, 16 bit | `mp4a` | [data] |
| Maker note size code (box + 0x457c) | 0x0b | 0x0b (stock FHD) | [data] |
| Sample tables | `co64`, no `ctts`, no `stss`, no `sdtp` | `stco`, `ctts`, `stss`, `sdtp` | [data] |
| H.264 | High, level 5.1, CAVLC, every picture IDR, 2 slices a picture (MB 0 and 4080), scaling lists in the PPS | High, level 4.0, CABAC, 1 slice, long GOP | [data] |
| Stripe record (box + 0xa989) | 2 stripes {34 rows, MB 0, 1 slice} {34 rows, MB 4080, 1 slice} | stock FHD: none; 4K / open gate: 2 stripes of 4 slices | [data] |
| Rate | 127 Mbps in this clip (265 KB a picture at 59.94) | 21 Mbps | [data] |

Read in the firmware (postboot2, firmware 1.6): [disasm]

- The MP4 reader scans `moov` / `udta` at `0xe5b13c`; for the `PANA` (or `LEIC`) box it calls `0xfcfe14`, and any
  answer other than 0 fails the file (`0xe5b164` -> `0xe5b324`).
- `0xfcfe14` passes the two bytes at box + 8 as one word to `0xd4ef9c` and answers 0xf when that returns 0.
- `0xd4ef9c`: 0x4000, 0x4300, 0x4400, 0x4800, 0x4d00 return 5; 0x4600, 0x4e00 and seven 0x5x00 words return 1; a
  0x91xx word is looked up in a one-row table (`0x102d9a0`: sub id 0x2c, flags 0), so every 0x91xx word returns 0.
  This is the gate the open gate mark `91 07` -> `48 00` passes (19 Dec, found then by trial on the camera). A Hidden
  quality clip carries `91 11`, and `fix_fhd` leaves the header as recorded (b38), so the reader refuses every
  Hidden quality clip before it looks at audio or video. On the camera this should show as an unsupported file or the
  toast, with no freeze. [inference from the open gate clips before 19 Dec; the symptom of P1090703 is not known yet]
- The player's sample entry reader accepts `twos`: `0xfc9040` - `0xfc9080` sets the audio kind `this + 0x208` to 0x84
  for `mp4a` and 0x80 for `twos`, any other entry fails. The player's audio set-up `0xf90074` switches on the track
  record's + 0x158 with five cases (decoder kinds 7, 0, a virtual call, 6, 5). Which case LPCM takes and whether its
  decoder runs on this body is NOT found.
- The writer of the box (`0xfd1148`) and its own check (`0xfd0d80`) gave the field layout above. `0xfd0d80` is not the
  player's gate: it has no 4K size.
- The quality table (`0x5363e0`, 0x40 bytes a row, tag at + 0x0c) lists the tags: `AM` is the row of mode key 0x9c.
  The tags of the other seven Hidden qualities are not known (no clips yet).

What can still stop a Hidden clip once the header gate is passed: [inference]

1. The tag `AM`: no compare of tag texts was found in postboot2 (the texts exist only in the recorder's table). Open
   gate clips were only tested with header and tag `QSD` changed together.
2. LPCM audio: see above, open.
3. ALL-I only: two slices a picture with a stripe record, in a 1920x1080 clip. The player may set up a FHD clip for
   one decoder core (the Native chain: a wrong decoder class froze the camera). CAVLC and level 5.1 with FHD are also
   new to this player. The five long-GOP Hidden qualities have no clip yet:
   their slice count, entropy coding and level are not known.
4. Data rate: up to 200 Mbps is twice the camera's highest stock rate.
5. The time check of the decode filter (Native chain, step 3): a 59.94 clip with 180000 time scale is stock, so this
   is unlikely. The log shows it.

Hidden qualities (G80 ids, `feat.c` `VQ_ID`): 0x2f / 0x32 / 0x39 = FHD 60p / 30p / 24p ALL-I, 0x30 / 0x33 / 0x3a =
FHD 60p / 30p / 24p long GOP ~100M, 0x31 / 0x34 = FHD 60p / 30p ~50M. All eight record LPCM and need the muxer
repair. All eight fail at the header gate [disasm + inference: only the 60p ALL-I header was read in a file].

Probe `HQ_PB` (`XCF=-DHQ_PB=1`; default 0: the default build is byte-identical, `286db903...`, checked):

- `expo.c` `hq_mark`, NOVA.CFG `hqpb` (default 2): after the muxer repair a 1920x1080 clip with a 0x91 header gets
  the mark. 0 = none, 1 = `48 00` only, 2 = `48 00` + tag `03 'QSD'`, 3 = `48 00` + tag `03 'FHD'`. Video, audio and
  sample tables stay as recorded. The toast "Clip audio repaired" also shows for the mark.
- `opengate.c`: the Native fix hooks also log (no player word changes for a clip that is not a Native size).
  `A:\HQ<visit>.LOG`, written 3 s after the camera is back on the shooting screen: `N` = clip set-ups in the visit,
  then for each of the first six: `R` = track record + 0x11c .. + 0x168 (size, file format, class + 0x124, rate code
  + 0x128, time values, audio part), `F` = count and first decode filter format (scan, width, height, rate,
  `this + 0x158`), `U` = time check count and first 4 / last 4 calls (picture time, kept time, kind |
  `this + 0x15c` << 8), `E` = decode filter error reports (count, first 3: error, source line). The timed
  `A:\NF<visit><1|2>.LOG` (5 s and 11 s into playback, first clip only) stays for a visit that ends in a freeze.
- Build `developer/out/hqpb1/probe/GX80LDR_nova.BIN`, sha256
  `c981312c07812d7221b797ab337dd97435eb427938aec07443548df6263e9973`; release: 486728 B NOVA.BIN, 478488 B payload;
  `_end` 0x911fb4 / payload 0x90ffb4 (limit 0x910000; 76 bytes left below it, `hdr_mem` 0x90f400), `.g80hi` end
  0xd1f2a0.

Reading the round:

| Result for the Hidden clip | Meaning | Next |
|---|---|---|
| Plays with sound | header (+ tag) was the only gate | `hqpb 1` to see whether the tag matters; the other seven qualities; then the mark goes into the default build |
| Plays without sound, or sound wrong | LPCM path | `R` audio words against the control; the audio case of `0xf90074` |
| Toast, `N` counts no set-up for it | the reader still refuses the file | `hqpb 3`, then the reader's next checks after `0xfcfe14` |
| Toast with `E` lines | decode filter error: code and line name the check | as Native playback 19 - 21 |
| Freeze, or toast after a few pictures with no `E` | decoder class for the two-slice FHD stream | `R` class against a 4K clip; class / stripe change in `nf_pl` for a FHD clip with a stripe record |
| Stutter, picture breaks up | data rate | the 30p and 24p ALL-I qualities (half and 3/8 of the rate) |

**Hidden quality playback, round 1 (1 Jan, owner's camera, probe `c981312c`, `hqpb 2`): FHD 60p ALL-I plays.**
Files and logs in `developer/out/clips_20261231/hq_round1/`.

- Before the probe the camera showed "This motion image cannot be played" on a Hidden clip, no freeze. [camera] That
  is the header gate's symptom.
- P1090705 / P1090706 (60p ALL-I, 195 / 182 Mbps, LPCM, marked `48 00` + `QSD`) play, no toast, no freeze; the owner
  found playback a little choppy. [camera] P1090707 (30p ~95M long GOP, marked): its result and the sound are not
  reported yet.
- Log: track record + 0x124 = 7 (a frame class; the two-field class of the Native clips was 5), rate code + 0x128 = 5
  for 60p and 3 for 30p, + 0x138 = 180000 (30p: 90000), + 0x13c = 3003, stripes 34 rows / MB 4080. Format: scan
  0x100001, 1920x1080, rate 5994, frame duration 1501. No decode filter error (`E` 0) in any set-up. [camera] The
  player's set-up is consistent for 59.94 frames, so class and timing do not explain the choppiness.
- The time check hook ran once or twice per set-up for these clips (Native clips: every picture), so the log holds no
  picture times.
- Files: 60p ALL-I = 407 KB a picture at 59.94 (CAVLC, 2 slices); the camera's highest stock mode is 4K 30p 100M =
  417 KB a picture at 29.97 (CABAC). The Hidden 60p ALL-I stream carries about twice the bits a second of any stock
  mode. [data] Leading explanation for the choppiness: decoder throughput. [inference] Test: ALL-I 30p (~100M) and
  24p (~75M) against a stock FHD 60p clip.
- P1090707: CABAC, 2 slices, level 5.0, 94 Mbps, key pictures up to 1.5 MB. [data]

Round 2 probe (HEAD with the Focus readout, `HQ_PB`, timed `NF` files off for room): `developer/out/hqpb2/probe/`,
sha256 `9c8bc118e77fe6140951cd6f936016af508a5be37d95b72439213b6f71ae0c3e`; release: 487420 B NOVA.BIN, 479180 B
payload; `_end` 0x911fb4 / payload 0x90ffb4, `hdr_mem` 0x90f400. Default build of the same source unchanged
(`68c8d4dd...`, payload 0x90f3b4).

Default-build change, prepared and not in the source (`developer/out/hqpb2/default_mark.patch`): `hq_mark` with the
`hqpb 2` values in every G80 build, no key, no log hooks. Test build `developer/out/hqpb2/default_mark/`
(`4454beb8...`): + 216 bytes, payload end stays 0x90f3b4.

- 2 Jan 2027, Face AF (test) v8 round 8 result (rc33log, 3 clips Off / Hold / Hold + follow, logs and clips in
  developer/out/clips_20261231/faceaf_round8, scratchpad ft8s.py / vid26.py): no gain in this round (one clip per mode); the owner decides how face AF continues.
  - Face softer than 60 % of the still sharpness (fixed eye band, MP4): lean / sit-back part Off 9.3 s, Hold 10.4 s, Hold + follow
    10.1 s; head turn Off 2.3 s, Hold 5.1 s, Hold + follow 3.6 s. One clip per mode.
  - Hold: the clamps lowered a counter 0 times in the Hold clip and 2 times in the Hold + follow clip; the still part of the Hold clip
    had no camera search, the Hold + follow clip had one (6.5 s). The turn gate (d / 2) fired on 2 of 2 sit-backs in both On clips
    (sitting back shifts the eye midpoint sideways), so it held the clamps during real moves; in the Hold clip the delayed search ran
    into the next lean-in the wrong way (1558 -> 1151 while d went 37 -> 61).
  - Follow: right direction on all 4 moves, 2-18 steps, no camera search during any move (Off: 3 searches in 4 moves), but the time
    to settle within 50 of the final lens was 2.5-3.5 s, not shorter than Off (1.8-3.8 s).
  - What stays: the eye-distance record 0x1d993b0, the wobble / re-send findings, the reference and p1 error numbers (rounds 4-7),
    the search-direction study (0x16690c wrapper, unbuilt) and the AF_LOG tools. Rounds 1-8 are the evidence if face AF is reopened.
