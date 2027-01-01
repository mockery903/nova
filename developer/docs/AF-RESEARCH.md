# AF research: making G80 contrast/DFD video AF feel modern

Desk research, 1 Jan 2027. Goal: less visible wobble/pulsing, fewer hunts, direct pulls without
overshoot, sticky face tracking, within ~1 KB code and the camera's own AF tasks.

Legend: **[S]** = stated by the cited source. **[I]** = my inference for NOVA, not in any source.
Where nothing public exists, it says so.

---

## TL;DR

- **No camera mod project has published a real contrast-AF algorithm improvement.** Magic Lantern,
  CHDK and the GH-series hacks give manual lens control (follow/rack focus, stacking, distance
  override) but leave the maker's AF loop alone. The only mod scene that claims AF *behaviour*
  gains is the Fujifilm Discord mods, and they change parameters and flags (AF rate, smoothing,
  search and tracking modes), not the algorithm. That is the same kind of work NOVA already does. [S, see §1]
- The "GH5 AF mod" is the **179° shutter-angle settings trick** (Feb 2018), not firmware code.
  Panasonic then folded the gain into firmware 2.3. I found no public GH5 custom-firmware AF mod. [S]
- The industry answer to pulsing is a **state machine with a stopped "wait" state plus hysteresis
  on restarts**. The wobble should be small enough not to be seen, scaled to depth of field, and
  should only run when something changed. Several patents (Canon, Hitachi and others) describe
  this. [S]
- Panasonic says DFD should make wobbling unnecessary in continuous AF: predict distance, move
  there, then run a short contrast refinement. On the G80, DFD plus tables we already reach are
  the lever for direct pulls. [S for Panasonic's claim, I for applying it]
- The best visible benefit per byte, in order: (1) restart hysteresis and a longer trigger while
  recording (tables, about 0 B), (2) a smaller wobble or none in the stable state (tables, 0–60 B),
  (3) a face/area switch hysteresis with a hold on face loss (about 100–200 B), (4) a DFD-first
  pull with a one-sided slow approach (about 100–300 B, needs RE), (5) a 3-point parabolic peak
  fit (about 60–120 B, needs access to the contrast samples). Details in §4.

---

## 1. What other modders did with AF

### Magic Lantern (Canon DSLRs)
- Focus features are **manual lens driving in LiveView**: follow focus, rack focus, focus stacking and
  trap focus. Lua `lens.focus(num_steps, step_size 1..3, wait, delay)` moves the lens in relative steps.
  Step 1 "may get stuck or may be very slow on some lenses". With `wait=false` motion is smoother but
  status is inaccurate and it has crashed some cameras. [S] https://builds.magiclantern.fm/lua_api/modules/lens.html
- The Lua `af` status only reflects Canon AF from a half-press, not ML's own lens moves. ML sits beside
  Canon's AF and does not replace it. [S] same page
- Rack focus: end points come from MF or AF, then step size and delay are set by hand per lens. The user
  guide trades smoothness against accuracy with the "Wait" flag. [S] https://www.dvinfo.net/forum/canon-eos-full-frame-hd/277941-auto-focus-lenses-racking-magic-lantern-0-1-6-a.html ,
  https://wiki.magiclantern.fm/ja:userguide
- An old limitation: the AF motor ran only at full speed when commanded with `PROP_LV_FOCUS`, so smooth
  pulls were hard. [S, 2009] https://www.dvinfo.net/forum/canon-eos-full-frame-hd/239055-software-rack-focus.html
- **DotTune AFMA** (dot_tune.mo) automates AF micro-adjust by sampling Canon's *phase-detect confirm
  flag* in RAM while it sweeps AFMA values. Users report mixed consistency. [S] https://www.magiclantern.fm/forum/index.php?msg=27211
- "Custom AF patterns" = choice of phase-detect AF point groups on DSLRs. This is not relevant to
  contrast AF. [S] https://magiclantern.fm/features.html
- Trap focus failed on low-contrast targets in tests. [S] https://www.magiclantern.fm/forum/index.php?msg=27356
- **I found no ML contrast-AF or LiveView video-AF algorithm.** [S, negative result]
- Takeaway for NOVA [I]: our rack focus (Fn A/B pull) is already at ML's level. ML's lesson is that
  smooth motion comes from **small steps with a steady cadence**, and lens command latency sets the
  floor.

### CHDK (Canon PowerShot)
- "Override Subject Distance" (0–65535 mm) overrides AF, and scripts call `set_focus(d)` after an AF
  lock. It is used for stacking and hyperfocal work. There is no AF algorithm change. [S]
  https://www.manualslib.com/manual/24652/Canon-Chdk.html?page=12 , https://stereo.jpn.org/eng/sdm/ubasic.htm

### Sony OpenMemories, Pentax, Nikon hacks
- Nothing AF-related found in these searches. [S, negative result] (OpenMemories-Tweak is known for
  unlocking the rec limit and settings, not AF. That is background knowledge, not verified here.)

### Panasonic GH-series (PTool / GH2–GH3 hacks)
- These hacks were about codec and bitrate. I found **no AF-related patches** in the searches.
  [S negative + I background]

### The "GH5 AF improvement mod"
- The well-known one is **vlogger YodaYeo's 179° shutter-angle trick** (Feb 2018). It switched the
  shutter from speed to angle and set 179°. Users worldwide reported much better video AF. It was a
  setting, not code. [S] https://fstoppers.com/gear/are-panasonic-gh5-auto-focus-issues-finally-resolved-firmware-update-23-256806
- Panasonic firmware 2.3 then matched or beat the hack at a normal 180°, with much better face-detect
  AF. [S] same. Firmware 2.4 (and G9 1.2) improved "tracking performance and minimizing of
  backfocusing in continuous AF mode with 225 AF points", and refined subject detection and automatic
  area selection. [S] https://www.cined.com/massively-improved-autofocus-performance-for-gh5s-gh5-and-g9-with-new-firmware/
- GH5 fw 2.0: a reviewer saw the camera "pulses less frequently to reconfirm" and pull "more
  naturally", about a 10% accuracy gain. [S, one informal test] https://slrlounge.com/panasonic-gh-gh5-gh5s-g9-firmware-updates-is-great-but-still-struggles-with-af-wedding-dance-test
- **I found no public Reddit GH5 custom-firmware AF mod and no code.** If the owner has a specific
  thread in mind, it did not come up. [S, negative result]
- Why 179° might help [I]: at 180° the camera may lock shutter and frame timing in a way that changes
  when the AF evaluation is sampled, or which code path runs. **A zero-byte G80 test:** film the same
  pull and pulsing scene with shutter angle (NOVA has it) at 179° vs 180°, and at 1/50 vs 1/60.

### Fujifilm community mods (X-T5/X-H2 generation, Discord, about 2024–25)
This is the closest analogue to NOVA: parameter and flag patches to the maker's AF. [S for all bullets]
https://www.fujirumors.com/edvard-misquotes-fujirumors-and-shows-how-much-fujifilm-modders-have-improved-5th-gen-camera-autofocus/
- **AF rate 15 → 24 calculations/s** (stills and video). Their note says "the 24-calculation rate is
  what makes the smoothing difference".
- **Smooth Fuji**: unlocks Fuji's smoothing option for non-LM lenses, which means less stepping.
- **Search fix**: starts searching at once on low or no contrast. This is the *opposite* of what video
  wants (NOVA's 0.4 s trigger), because it aims at stills.
- **Tracking fix**: always uses the fast tracking mode. **Multi fix**: prefers the nearest subject
  (like NOVA's AF Near).
- There are no benchmark numbers. The evidence is qualitative.
- Takeaway [I]: the gains came from (a) a faster AF loop and (b) existing smoothing paths that the
  maker had locked. On the G80, look for any per-mode **AF evaluation rate** or a
  **video-only smoothing or lens-drive profile** used by other bodies or lenses, and unlock it.

### Olympus OM-1 community firmware
- The hack ports the OM-1 II firmware to the OM-1. I found no AF-specific claims. [S]
  https://www.dpreview.com/forums/posts/71340213/

---

## 2. Panasonic DFD in detail

### What DFD does (Panasonic's own statements)
- DFD "calculates the direction and the amount to move the focus lens at a single movement by
  predicting it with 2 images that have different depth of field". [S]
  https://help.na.panasonic.com/answers/features-what-is-dfd-depth-from-defocus-technology-dmc-gh4-dc-lx100m2
- It uses a per-lens **bokeh profile** (out-of-focus characteristics) stored in the **body** for
  Panasonic G lenses. That is why Olympus and Sigma lenses get no DFD. The bokeh differs on each side of
  focus, so "just using two images, it's possible to get the direction". [S]
  https://www.imaging-resource.com/news/panasonic-executive-interview-part-i-why-no-long-teles-and-depth-from-defoc/
- Sequence: predict distance → move quickly there (example: calculated 2 m → lens to about 2.x m) →
  "we use contrast detect to make small adjustments, but it's only across a very small distance".
  Overshoot is "very, very small". [S] same
- Continuous AF: from the bokeh the camera can tell whether the subject moved nearer or farther;
  "in this system, there is no need for wobbling". [S] same
- DFD needs dedicated image-processor hardware and cannot be added by firmware to older bodies. [S] same
- The generic DFD model (patent literature): image = scene ⊗ PSF(d). Two images at different focus
  positions (different PSFs) let you solve for distance d. One method uses the **ratio of PSF peak
  values** between the two images. Magnification change between the two focus positions is a known
  error source. [S] https://www.google.com.au/patents/US9134126 ,
  https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/9961329
- Two-image DFD fails when the images are misaligned or the scene moves between them, which gives a
  wrong estimate *and direction*. [S] https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/8411195

### Why video still wobbles in practice
- Reviewers say DFD's "main shortcoming was reliably predicting movement and driving the AF system
  to match", and that it is "more prone to hunting or 'wobble'". [S] https://www.dpreview.com/reviews/5822237502/3 ,
  https://www.techradar.com/news/panasonic-just-fixed-the-biggest-weakness-of-its-lumix-mirrorless-cameras
- Panasonic itself admitted in 2021 that DFD "still needs work". [S] https://petapixel.com/2021/03/30/panasonic-recognizes-that-its-dfd-autofocus-still-needs-work
- Panasonic's explanation for moving to PDAF (S5II, 2023): they had avoided PDAF over image-quality
  costs (pixel loss) and solved those costs later. [S] https://panasonic.com/global/consumer/lumix/lumix-blog/s5m2_s5m2x_3.html
- Even the S5II falls back to contrast/DFD in some video modes (1080p 60/120 10-bit, 3.3K). [S]
  https://www.engadget.com/panasonic-s5-ii-review-the-full-frame-vlogging-camera-youve-been-waiting-for-150028638.html
- [I] Likely reasons the G80 still pulses: (a) DFD needs a usable blur difference. Near focus the
  blur change is tiny and noisy, so the firmware falls back to a contrast wobble to *confirm*, and that
  confirmation wobble is what users see as "breathing". (b) A moving subject or camera breaks the
  two-image assumption, so the estimate is distrusted and the firmware re-searches. (c) The DFD
  profile exists only for Panasonic lenses. **With non-Panasonic lenses, expect pure contrast
  behaviour**, and testers should be told this.

### How later Panasonic bodies reduced pulsing before PDAF
- Firmware notes speak only of "AF tracking performance in video improved", better low-contrast AF,
  and better area selection and backfocus. No note mentions "wobble". [S]
  https://www.cined.com/massively-improved-autofocus-performance-for-gh5s-gh5-and-g9-with-new-firmware/ ,
  https://panasonic.com/lumix/firmware2018.html
- Later bodies exposed **AF Custom Setting (Video)** with these settings [S]:
  - **AF Speed**: [+] faster focus moves, [−] slower.
  - **AF Sensitivity**: [+] refocuses at once when the distance changes, [−] waits, so focus doesn't
    jump when something crosses the frame.
  - (Stills) **AF Area Switching Sensitivity** sets how readily AF switches area when the subject
    leaves it.
  https://help.na.panasonic.com/answers/how-to-customize-the-auto-focus-settings-for-video-recording-dc-gh5-dc-gh5s/ ,
  https://www.panasonic.com/content/dam/common/Global/Learn-More/lumix-af-guidebook/LUMIX_AF_Guidebook_S1R_S1_Sep_19.pdf
- [I] The G80 has none of these menus. **NOVA already owns AF Speed (0x50aa0 table).** "AF
  Sensitivity [−]" maps closely to our **search-trigger delay / low-contrast counter**. "Area
  switching sensitivity" maps to our **area-winner override**. We can rebuild Panasonic's own later
  tuning UI from levers we already have.

---

## 3. Contrast-AF algorithms: literature and industry

### Hill climbing vs wobbling
- Wobbling (a small back-and-forth drive to read the direction) suits video. Hill climbing (a scan
  for the maximum) suits stills and is slower. [S] Canon/Sony video-AF patents, e.g.
  https://patents.google.com/patent/US6683652B1/en
- **Wobble amplitude vs depth of field (Canon US6525771):** "the sharpness varies to a greater
  extent accordingly as the depth of field is shallower". Amplitude is chosen from an aperture table,
  larger when stopped down and smaller when wide open, and raised with AGC gain (noise). The wobble
  "is normally set to be sufficiently small to be indiscernible by visual sensations". [S]
  https://patents.google.com/patent/US6525771B1/en
- Another patent sizes the wobble so that image shake from the **magnification change (focus
  breathing)** stays unobservable. [S, patent search snippet] So visible "pulsing" is partly breathing,
  and lenses that breathe a lot need a smaller wobble.
- The drive/stop repetition shows as "non-smooth discontinuous motion" in video. [S, patent search
  snippet, US7456898 / US7719605 family]

### The wait state and restart hysteresis (anti-pulsing)
- Standard structure: **wobble → (direction found) hill-climb → peak → WAIT with the lens
  stopped**. Return to wobbling only when a gyro reports movement, the contrast changes, or face info
  changes. [S, patent search snippet (US10148866 family)]
- Restart rule: store the AF evaluation value at focus, and restart only when it changes by a set
  **percentage** (panning or subject change). [S] Canon video patents
  https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/7456898
- **Hitachi JP6302679B2, the decaying threshold:** store the in-focus contrast VFp, and each frame
  compute VFd = |VFn − VFp|. When VFd ≥ th1, arm a second threshold th2 that starts high (th2b) and
  **decays over time** to th2_min while VFd stays ≥ th1. Restart AF when VFd ≥ th2. Reset if VFd
  falls below th1. Short blips (a passer-by, a flash) are ignored, and a lasting change restarts fast.
  The stated aim is to stop the lens going back and forth. [S] https://patents.google.com/patent/JP6302679B2/en
  - [I] This maps directly onto the G80's low-contrast counter. Today it is a fixed 0.4 s timer. A
    decaying threshold gives both stickiness and responsiveness.

### Going direct: peak prediction instead of overshoot
- Three-sample models: a parabola through 3 focus scores gives the vertex. A **Gaussian** (fit on
  log scores) or a **Lorentzian** can be solved from 3 points, and the sample step should relate to the
  curve width. [S] https://arxiv.org/pdf/2006.08610 ,
  https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/12242169
  - Closed form (equal step h, samples f0 f1 f2 at x−h, x, x+h): `x* = x + h·(f0 − f2) / (2·(f0 − 2f1 + f2))`.
    Use ln(f) for the Gaussian version. [I, standard math]
- Rule-based search (Kehtarnavaz & Oh 2003) picks a coarse, medium or fine step from the score
  trend, which cuts steps and overshoot. Later work ported it to TI DM270/DM350 camera SoCs. [S]
  https://cs.uwaterloo.ca/~vanbeek/Publications/prl-2015.pdf , https://library.imaging.org/jist/articles/49/2/art00003
- **Learning to Autofocus** (Herrmann et al., CVPR 2020, Google): a CNN predicts the in-focus slice
  from one or two frames (dual-pixel input helps), about 3.6× lower error than the best baseline.
  [S] https://openaccess.thecvf.com/content_CVPR_2020/html/Herrmann_Learning_to_Autofocus_CVPR_2020_paper.html
  - [I] It is not portable to the G80, but the idea (estimate once, move once, refine once) is
    exactly the DFD flow. The lesson is to trust the estimate and keep refinement short.
- Hybrid AF in PDAF bodies: a coarse move from the defocus estimate, then a contrast fine move. The
  contrast method only covers a narrow defocus range. [S, hybrid AF patents in search results] DFD
  plays the PDAF role here.

### Video behaviour spec from phones
- Android Camera2 `CONTINUOUS_VIDEO`: "suitable for good quality video recording; typically this
  means **slower focus movement and no overshoots**", vs `CONTINUOUS_PICTURE` "as fast as possible".
  [S] https://developer.android.com/reference/android/hardware/camera2/CameraMetadata#CONTROL_AF_MODE_CONTINUOUS_VIDEO
  This matches the NOVA finding that slower speed gives much less overshoot.

### Face-priority AF
- Rahman & Kehtarnavaz (IEEE TCE 2008): the focus decision is made from the detected face area and
  plugged into the rule-based AF, in real time on a camera platform. [S]
  https://unpaywall.org/10.1109%2FTCE.2008.4711194
- A forum user's verdict on GH5 face AF: if it "didn't hunt when the face was lost", it would cover
  50%+ of the need for manual focus. [S, anecdotal] (via the fstoppers/premiumbeat search results)
- Fuji "Tracking Sensitivity" (0..4) = how long the camera waits before switching to a new subject.
  [S] https://shopusa.fujifilm-x.com/discover/how-to-choose-the-right-fujifilm-x-t5-autofocus-settings/

### Predictive tracking
- No public details for Panasonic. Standard practice [I]: keep the last 2–3 DFD or peak positions
  with timestamps. If they trend one way, lead the target by velocity × latency. This is cheap
  (a few multiplies) but risky. Fuji's and Panasonic's later notes point to detection and area
  selection as the bigger wins than prediction.

---

## 4. Concrete ideas for NOVA, ranked by visible benefit per byte

Bytes are rough Thumb-code guesses. "Lever known" = something from the owner's list of what NOVA
already reaches.

| # | Idea | What users see | Cost | Lever known? | Basis |
|---|------|----------------|------|--------------|-------|
| 1 | **Recording-only stickiness**: longer search trigger (0.4 → 0.8–1.2 s) while REC, optionally a "Sensitivity" row (−2..+2) | Far fewer re-hunts when someone crosses the frame or on low contrast | ~0 B (table), ~40 B to swap on REC | Yes (low-contrast counter) | Panasonic AF Sensitivity [−] [S]; restart hysteresis patents [S] |
| 2 | **Smaller wobble while in focus / recording** (wobble step coefficients ×0.5 or less); scale by aperture if cheap | Pulsing/breathing much less visible | 0 B (table) to ~60 B (aperture-keyed) | Yes (wobble coefficients) | Canon US6525771 amplitude ∝ DoF, "indiscernible" [S] |
| 3 | **Decaying restart threshold** (Hitachi): replace the fixed counter with th2 that decays from high to low while the change persists | Ignores blips, yet re-focuses fast on real change | ~80–150 B hook | Partly (needs the contrast value at lock) | JP6302679B2 [S] |
| 4 | **Area-switch hysteresis + hold on face loss**: a new winner area must beat the current one by a margin for N scans; on face loss, freeze the lens ~1–2 s before searching | Sticky subject, no jump to background, no hunt when a face turns away | ~100–200 B | Yes (area winner override, per-area peaks) | Panasonic area-switching sensitivity, Fuji tracking sensitivity, GH5 fw 2.4 backfocus fix [S] |
| 5 | **Face-weighted winner**: restrict the winner to areas overlapping the face box | Focus stays on the face, not on high-contrast clothing or background | ~80–150 B if the face box is in RAM | Unknown (need the face box address) | Rahman & Kehtarnavaz [S] |
| 6 | **DFD-first pull + one-sided slow approach**: at search start, move at speed to DFD estimate minus a small margin on the near-approach side, then finish at slow speed (ease-out) | Confident "cine" pull, no overshoot/return | ~100–300 B, needs RE of the move command | Partly (DFD estimate, lens pos/limits known) | Panasonic's own DFD sequence [S]; Android "no overshoots" [S]; easing [I] |
| 7 | **3-point parabolic/Gaussian peak fit** on the scan samples: stop the scan one step past the peak and jump to x* | Shorter scans, no big overshoot-and-return | ~60–120 B, needs the contrast samples per step | Partly (per-area peak positions, not samples) | Microscopy/camera AF curve-fit literature [S] |
| 8 | **Search range limit while recording** (clamp the search to ± around the current distance, or an Fn "limiter") | No full-range hunt to infinity or MF end in low light | ~40–80 B | Yes (lens limits) | [I] (pro bodies ship focus limiters; not sourced here) |
| 9 | **Look for a higher AF evaluation rate / locked smoothing profile** in video mode | Smoother tracking | 0 B if it is a table | Unknown | Fuji mod 15→24 calc/s, Smooth Fuji unlock [S] |
| 10 | **Shutter-angle test** 179° vs 180°, 1/50 vs 1/60 | Possibly better AF for free | 0 B (test only) | Yes (shutter angle exists) | GH5 179° hack [S]; mechanism unknown |

### Suggested order [I]
1. **Tests with 0 bytes first** (#1, #2, #10): change tables by hand, then film the same 3 scenes:
   a static face, a person crossing in front, and a pull from near to far. Compare with stock.
2. If #1 and #2 help, make them **REC-only** (swap tables at record start and stop) and add one
   row. This gives most of the "2026 feel" for about 50 B.
3. Then #4 (stickiness) on the existing area-override hook, because it reuses code that AF Near
   already has.
4. #6 and #7 only after RE shows where the scan step and move command are. They give the biggest
   "direct pull" gain but cost the most bytes and the most risk.

### Honest limits
- No public source describes the G80's internal AF state machine. Everything about which of our
  levers maps to "wait state" or "confirmation wobble" is [I] until a log confirms it.
- Third-party lenses have no DFD profile, so #6 does nothing there.
- A wobble that is too small cannot read direction at deep depth of field or high ISO noise. The
  Canon patent raises the amplitude when stopped down and at high gain for this reason. A fixed
  ×0.5 cut can increase hunts in low light, so test at ISO 3200.
- I found no public GH5 Reddit AF-mod code. If the owner has a link, it is worth a direct read.

---

## Sources (main)
- Panasonic DFD FAQ: https://help.na.panasonic.com/answers/features-what-is-dfd-depth-from-defocus-technology-dmc-gh4-dc-lx100m2
- Panasonic DFD interview (Imaging Resource 2014): https://www.imaging-resource.com/news/panasonic-executive-interview-part-i-why-no-long-teles-and-depth-from-defoc/
- PetaPixel, DFD still needs work: https://petapixel.com/2021/03/30/panasonic-recognizes-that-its-dfd-autofocus-still-needs-work
- S5II developer interview: https://panasonic.com/global/consumer/lumix/lumix-blog/s5m2_s5m2x_3.html
- DPReview S5II: https://www.dpreview.com/reviews/5822237502/3
- GH5 179° hack / fw 2.3: https://fstoppers.com/gear/are-panasonic-gh5-auto-focus-issues-finally-resolved-firmware-update-23-256806
- GH5 2.4 / G9 1.2: https://www.cined.com/massively-improved-autofocus-performance-for-gh5s-gh5-and-g9-with-new-firmware/
- SLR Lounge fw test: https://slrlounge.com/panasonic-gh-gh5-gh5s-g9-firmware-updates-is-great-but-still-struggles-with-af-wedding-dance-test
- Panasonic video AF settings: https://help.na.panasonic.com/answers/how-to-customize-the-auto-focus-settings-for-video-recording-dc-gh5-dc-gh5s/
- Fuji mods: https://www.fujirumors.com/edvard-misquotes-fujirumors-and-shows-how-much-fujifilm-modders-have-improved-5th-gen-camera-autofocus/
- Magic Lantern Lua lens: https://builds.magiclantern.fm/lua_api/modules/lens.html
- ML DotTune: https://www.magiclantern.fm/forum/index.php?msg=27211
- CHDK manual: https://www.manualslib.com/manual/24652/Canon-Chdk.html?page=12
- Canon wobble amplitude vs DoF: https://patents.google.com/patent/US6525771B1/en
- Canon interchangeable-lens video AF: https://patents.google.com/patent/US6683652B1/en
- Hitachi restart hysteresis: https://patents.google.com/patent/JP6302679B2/en
- Canon restart by % change: https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/7456898
- DFD PSF patents: https://www.google.com.au/patents/US9134126 , https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/9961329 , https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/8411195
- Curve-fit AF review: https://arxiv.org/pdf/2006.08610
- Learning to Autofocus: https://openaccess.thecvf.com/content_CVPR_2020/html/Herrmann_Learning_to_Autofocus_CVPR_2020_paper.html
- Face-priority AF: https://unpaywall.org/10.1109%2FTCE.2008.4711194
- Rule-based AF lineage: https://cs.uwaterloo.ca/~vanbeek/Publications/prl-2015.pdf
- Android video AF spec: https://developer.android.com/reference/android/hardware/camera2/CameraMetadata#CONTROL_AF_MODE_CONTINUOUS_VIDEO
