# AF from face size: using face-size change to keep video AF on the face

Desk research, 1 Jan 2027. Follows [AF-RESEARCH.md](AF-RESEARCH.md); it does not repeat that file and points to its
ideas #3 to #7 where they overlap. The question: if a face is sharp and its size in the picture is known, can the
change in that size tell the camera that the subject moved nearer or farther, and by how much, so the lens can go
straight there instead of waiting for contrast to drop and then searching?

Legend as in AF-RESEARCH.md: **[S]** = stated by the cited source. **[I]** = my inference for NOVA. **[log]** = from
NOVA's own AF logs. Items seen only in search snippets (not the full text) are marked **[snippet]**.

---

## TL;DR

- **The idea is prior art, and it works as a trigger and for direction.** Fotonation (US8970770) moves the lens to
  the distance for the new face size and then refines on contrast. Canon (US9160916) uses the size change of the face
  to decide "approaching" or "moving away", follows with a faster drive in that direction, and limits refocusing while
  the size stays within a threshold. Sony (US8068164) uses a low-pass filtered face size to bound the contrast search
  to a narrow range around the estimated distance. [S]
- **The cheapest win is the trigger, not the jump.** A size change that persists says the subject moved, so the
  search can start at once, in the known direction, instead of after the 2-5 s of low contrast. That in turn lets the
  stock AF be made much stickier (higher pulse guard 0x4eae0, later restart) without losing response, because real
  moves no longer depend on those thresholds. A stable size can also veto the directed-path "pulse" searches (W+0x22
  path, rc18log). This needs only the face box, not a lens map. [log + I]
- **rc19log (v3 round, six clips) check [log]:** full searches during the 15 s still / talk cue were rare in this round
  (`! search start` 0 in five clips, 1 in clip 5 with guard 18). W+0x22 reached the stock guard 18 in clips 1 and 5 and
  stayed at 15 or below in both guard-30 clips. So guard 30 already keeps the directed path quiet at 0 B; the face-size
  veto only adds value where that is too strict (real moves), which is what the trigger covers.
- **The lens map is easier than it looks.** By Newton's lens equation the lens extension is proportional to the image
  magnification, and the face width is proportional to the magnification too. So the lens position is a straight line
  in face width: `p = p_inf + k * w`. One confirmed lock gives `k`; the infinity position `p_inf` is approximated by
  the lens's far limit, readable on the G80 (AF engine S+0x0c; the limit may lie a little past true infinity). The predicted target is `p1 = p_inf + (p0 - p_inf) * w1 / w0`. No focal length, no real face
  size, no lens table. [I, standard optics]
- **Size alone cannot finish focus.** The relative distance error equals the relative width error. At 25 mm f/1.7 and
  1 m the depth of field is about +/-4 %, so a 2-3 % width jitter is already half of it. Size gives trigger, direction
  and a coarse jump; contrast or DFD must do the last step. [I]
- **Blocking unknown:** where the G80 keeps the face box, how often it updates, and how much it jitters. Nothing below
  can be built before that is found and logged. A lead: Panasonic writes the face boxes into the JPEG MakerNotes as
  int16 centre x / y and width / height on a 320-wide scale (ExifTool FaceDetInfo), so the same numbers can be searched
  for in RAM. [S for the EXIF format, I for the search method]

---

## 1. Prior art

| Source | Who | What it does with face size | Final touch |
|---|---|---|---|
| US8970770 "Continuous autofocus based on face detection and tracking" https://patents.google.com/patent/US8970770 | Fotonation (now Adeia) | Distance "inversely proportional to the size in pixels of the detected face", scaled by resolution and 35 mm focal length; the lens can move straight to the position for that distance (formula or LUT). In continuous mode, "if the face size has increased, it can be determined that the subject has moved in front focus", lens moves closer. A new face gets a rough focus to face distance; a known face with unchanged size needs no adjustment. [S] | Contrast on the face rectangle or eye region. If the size did not change and contrast stays above a level, "the focus position is not adjusted"; if contrast drops with no size change, "a fine refocusing may be done around the current focus distance". [S] |
| US9160916 "Focus adjustment apparatus with a size detector" https://patents.google.com/patent/US9160916 (also US9124799) | Canon (priority 2011) | Face size from the eye interval ("a distance between at least two organs"), 10-frame moving average, at 60 cycles a second. Size above the reference by more than THnear = approaching, below by more than THfar = moving away. Threshold starts below the depth of field for the zoom position, scales with f-number (`Th2 = Fno / Fbase * Th`), is raised 1.5x for low face reliability and 1.5x for a side face, capped at 2x the reference. **THfar = 1.5 x THnear** because a turning head shrinks the eye interval and looks like "moving away". A stability timer resets when the second difference of the averaged size exceeds 10 % of the size. [S] | Size change above threshold: drive follows the subject, hill climbing at higher speed than the micro drive, faster while the size keeps growing. Below threshold: the following drive is limited and the normal micro drive (wobble) runs on contrast. The visible text gives no formula from size ratio to lens travel. [S] |
| US8068164 "Face recognition auto focus apparatus for a moving image" https://patents.google.com/patent/US8068164 (family EP2037320, US2009/0073304) | Sony (priority 2007) | `Df ~ Wref * (f / Wi) * (Ws / Wf)` from a reference face width; face size low-pass filtered; the lens moves only within a range around the estimated distance plus an error margin and depth of field. Limits are dropped when the face frame moves a lot (movement relative to frame size over a threshold), on zoom / pan / tilt, or when no peak is found in time. [S] | Contrast (hill climb / wobble) on a face-weighted evaluation value, wobble synchronised to the face exposure. [S] |
| US7860386, US8379138 https://patents.google.com/patent/US7860386 , https://patents.google.com/patent/US8379138 | Sony | Reference face size as a range, giving a distance range; contrast scan limited to near that distance. [snippet] | Contrast scan. |
| US7733412, US8300139 https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/7733412 | assignee not checked | Face pixel count to distance by table, scaled by zoom; scan narrow near the estimate, width tied to depth of field. US8300139 uses a statistical relation between eye interval and face size. [snippet] | Narrow contrast scan. |
| US8520130 https://patents.google.com/patent/US8520130B2/en | assignee not checked | Warns that size-based distance can be wrong; compares it with the distance from focal length and focus position, trusts the face only when they agree. [snippet] | - |
| US2010/0208091 (cited in US8970770) | - | Picks the stored face size closest to the measured one and recalls its stored lens position (a learned (w, p) table). [snippet, as summarised in US8970770; not read] | - |
| US9519202 https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/9519202 | assignee not checked | Moving-subject AF that compares subject size (segmentation) at two lens positions to tell approaching from receding. [snippet] | Contrast. |
| Time-to-contact (tau) https://pmc.ncbi.nlm.nih.gov/articles/PMC3390210 | Lee 1976 and later | `tau = size / (d size / dt)` gives time to contact for constant approach speed, no real size needed. [snippet] | - |

Panasonic / Olympus: I found no Panasonic or Olympus patent or statement that uses face size change for video AF.
Not found is not the same as not used. [search]

**How the prior art maps size to lens position.** Three ways: (1) a physical formula with an assumed real face width
and the focal length (Sony, Fotonation), (2) a table from face pixels to distance, scaled by zoom (US7733412), (3) a
learned list of (size, lens position) pairs (US2010/0208091). None I read uses the size ratio against a lens position
learned at lock; that is the cheaper path for NOVA (§2). [S for 1-3, I for the last point]

**How they combine it with contrast / DFD / PDAF.** Always as coarse information: start point, search range, search
direction, or "do not refocus". The final position always comes from contrast. [S]

---

## 2. Algorithm for the G80

### 2.1 Why `p` is a straight line in `w` [I, standard optics]
Newton's form of the lens equation: `x_o * x_i = f^2`, with `x_o` the subject distance and `x_i` the image distance,
both counted from the focal points. The magnification is `m = f / x_o = x_i / f`. The lens extension past infinity is
`x_i = f * m`, and the face width in pixels is `w = W_face * m / pixel_pitch`. So `x_i` is proportional to `w`, exactly,
for a lens that focuses by moving as one unit. If the focus motor position is linear in the extension,
`p = p_inf + k * w` with `k` depending on the person's face width and the lens. Internal-focus lenses are not exactly
linear; over the range of a lean-in (about +/-30 % distance) a straight line is a fair first guess, and contrast
finishes the job anyway. Reference for the equation: https://en.wikipedia.org/wiki/Thin_lens#Newton's_equation (not
fetched; textbook result).

**Numbers from our own logs [log, rc19log round AFLOG90 / AFLOG94, Face/Eye, tripod, about 1 m]:** sitting back the
lens settles at about 1100-1250, leaning in at about 1650-1950. If `p_inf` were 0 the ratio 1.5-1.6 matches a lean
from about 1 m to 0.65 m; a `p_inf` of a few hundred makes the ratio larger. At p = 1150 and `p_inf` = 0, **1 % of face
width = about 11-12 lens units**. The stock wobble is 6-14 units; the pulse searches travel about 1000.

### 2.2 Error budget [I]
- Relative distance error = relative width error. 25 mm, f/1.7, CoC 0.015 mm, 1 m: depth of field about +/-4 %.
  At 12 mm or f/4 it is two to four times wider.
- Detector quantisation: if the G80's box has the EXIF scale (320 wide), a face at 1 m on 25 mm is about 70 units wide
  (face about 22 % of the frame width), so one step is about 1.4 %. Median over 3-5 detector updates is needed.
- Head turn: eye distance shrinks with cos(yaw), about -13 % at 30 degrees, which looks like "moving away" by 13 %.
  A face box width changes less with yaw, and box height hardly at all (if the detector does not force a square box).
  Canon's answer: a 1.5x larger "moving away" threshold plus a side-face gate. [S for Canon]
- Breathing: the image scale changes a little when the focus lens moves, and blur changes the detector box. Freeze `w`
  during any lens move and about 0.3 s after, and recalibrate only at a confirmed lock.
- Conclusion: the deadband should sit below the depth of field (Canon sets its reference threshold below it):
  `TH_near` about 2-3 % of `w` at f/1.7 if the measured jitter allows, `TH_far` 1.5x that, both scaled with f-number
  (Canon's rule). The measured still-face jitter decides the real value; if jitter is above about 3 %, size can only
  catch bigger moves and the gate must stay loose.
- "Moving" and "locked" must ignore the stock wobble (6-14 units, nearly every frame): moving = AF sequence state
  M+0 == 3 (search) or net travel over about 20 units in the last 0.3 s; locked = not searching and the mean position
  steady within that band for 0.5 s.

### 2.3 Staged design (each stage useful alone)

| Stage | What it does | Needs | Code [I, Thumb-2 guess] |
|---|---|---|---|
| **A. Gate** | While the face size is stable (inside the deadband) and the face is the same, block only the directed-path pulse: hold W+0x22 below W+0x14. Leave the low-contrast path W+0x26 stock: a stable size does not prove the face is sharp (e.g. after a lock on the background), and US8970770 still refocuses when contrast drops with no size change. | face box, update counter; W struct (known, 0x1dfd218) | ~120-180 B incl. median and state |
| **B. Trigger + direction** | When the size leaves the deadband for N detector updates in one direction, start the search now (force W+0x26 past W+0x16) and, if the start direction can be set, set it to near (bigger) or far (smaller). With B in place, the 0-byte tables can be set sticky (guard 0x4eae0 = 30, stock or later restart). | face box + the search start / direction word | +40-80 B |
| **C. Coarse jump** | Move the lens to `p1 = p_inf + (p0 - p_inf) * w1 / w0` (limited to a maximum step, clamped to the lens limits), then let stock AF refine with a short range. | B + a lens move that works while AF is on; p_inf ~ far limit S+0x0c | +120-200 B |
| C' (optional) | Two-point fit of `p` on `w` from two locks whose widths differ by at least 15 %; falls back to the one-point rule. | C | +60 B |

About 1,100 bytes are free in the default build (G80-STATUS, 1 Jan). A alone, or A + B, fits. C fits but competes
with everything else.

**Untested inference:** G80-STATUS says the table words act only from the next monitor (re)start, so stage A and B
must act on the live counters and thresholds in W (W+0x14 / W+0x16 / W+0x22 / W+0x26), per AF frame, from the lens
task hook (0x275416 -> rack_tramp). In the default build that hook is installed only while Rack focus is assigned to an
Fn button; it is always installed only in the AF_LOG build. Stages A-C need it permanently, and whether it runs before
or after the video AF monitor in the frame is unknown. Whether writing those counters from that hook is safe and takes
effect is not tested.

**What is proven for stage C [log / feat.c]:** command 0x1f moves the lens to an exact position, and a pull is a train
of such moves, one per frame (Rack focus, camera-verified 23-24 Dec). But Rack focus only runs in MF: it stops as soon
as the lens leaves MF or the AF engine wants the lens (`rk_ok()`). A move while continuous AF is active is NOT tested,
and the AF engine may fight or overwrite it. Cheaper alternative for C: write the predicted position into the AF
engine's own search target / start point (like Sony's range limit), if that word can be found. AF-RESEARCH #6 and #8
(DFD-first pull, search range limit) need the same RE.

### 2.4 Calibration and gates [I]
- **Lock moment** (store `p0`, `w0`, at every lock, not only the first): "locked" as in §2.2 (no search, mean
  position steady within the wobble band for 0.5 s), AF sequence state M+0 = 1 (monitor) or 4 (in focus), W+0x26 = 0.
  Refreshing at every lock matters: stock AF may follow a slow move by itself, and a stale `w0` would then trigger a
  needless search. Better, if found: the moment the stock monitor copies the contrast reference (area record +0x16 ->
  +0x60 at 0x16a3ac). Use a `valid` flag, not `p0 == 0` (one logged lens has 0 as its far limit).
- **Short dropouts:** keep the state through a missed detection; reset only after about 1 s without the face.
- **Same face:** face count >= 1 and the chosen face's centre moved less than half its width since the last update
  (or a tracking id if the struct has one). Otherwise: forget `w0`, stock AF.
- **Usable size:** `w` at least about 8 % of the frame width; smaller faces are too coarse.
- **Reset on:** zoom change (focal length word), lens change, photo / movie / crop / open gate / frame rate change,
  face loss over 1 s, a user AF action (half-press, touch, AF Near / Far, Rack focus).
- **Sample only real updates:** count new detector results (changed box or an update counter), not 60 Hz ticks, or the
  median just filters repeated values.
- **Fallback:** after a trigger or jump, if stock AF reports a search that ends far from `p1` (more than about 3x the
  deadband), drop the calibration and run stock until the next lock.

### 2.5 Pseudocode (integer only, runs per AF frame in the lens task hook)

```c
// state: valid, p0, w0 (last lock), wm (median size), dir_n, last_upd, lost_ms
void face_af_tick(void) {
    Face f;
    if (user_af_action() || zoom_or_mode_changed()) { valid = 0; dir_n = 0; return; }
    if (!read_face(&f) || !same_face(&f) || f.w + f.h < S_MIN) {  // missed detection
        if ((lost_ms += TICK_MS) > 1000) { valid = 0; dir_n = 0; }
        return;                                                   // stock AF meanwhile
    }
    lost_ms = 0;
    int moving = searching() || net_travel_300ms() > WOBBLE_BAND; // ignore the 6-14 unit wobble
    if (!moving && f.upd != last_upd) {                           // only new detector results
        last_upd = f.upd;
        wm = median3_push(f.w + f.h);                             // w + h until jitter is measured
        if (locked_now()) { p0 = lens_pos(); w0 = wm; valid = 1; dir_n = 0; }  // every lock
        else if (valid) {
            int d = (wm - w0) * 1000 / w0;                        // per mille size change
            int thn = TH_NEAR * fno() / FNO_BASE, thf = thn * 3 / 2;   // Canon: far 1.5x
            dir_n = d > thn  ? (dir_n > 0 ? dir_n + 1 : 1)
                  : d < -thf ? (dir_n < 0 ? dir_n - 1 : -1) : 0;
        }
    }
    if (!valid) return;
    if (dir_n >= N_CONF || dir_n <= -N_CONF) {                    // persistent real move
        int pinf = S_far_limit();                                 // S+0x0c, approx. infinity
        int p1 = clamp(pinf + (p0 - pinf) * wm / w0, p0 - MAX_STEP, p0 + MAX_STEP);
        p1 = clamp(p1, S_far_limit(), S_near_limit());
        if (STAGE_C && abs(p1 - lens_pos()) > MIN_JUMP) start_move(p1);
        else trigger_search(dir_n > 0);                           // stage B: now, near / far
        valid = 0; dir_n = 0;                                     // re-learn at the next lock
    } else if (dir_n == 0) hold_w22_below_w14();                  // stage A: pulse path only
}
```

Cost [I]: about 30 lines of C, roughly 250-350 B of Thumb-2 with all three stages, 120-180 B for stage A alone. One
division per detector update (ARM EABI division helper, or a reciprocal computed once at lock). CPU: well under 1 µs
per tick; no effect on the camera.

---

## 3. Eye distance or face box width?

| | Face box (w, h) | Eye distance |
|---|---|---|
| Available on typical camera detectors | Always: every detector outputs a box. Panasonic stores face boxes (centre x / y, w / h, up to 5 faces) in EXIF FaceDetInfo. [S] https://exiftool.org/TagNames/Panasonic.html | Only with eye detection. The G80 has Face/Eye Detection and marks one eye; whether it keeps both eye positions in RAM is unknown. Canon's patent measures size by the eye interval. [S] |
| Precision on a still face | Limited by the box grid (multi-scale detectors step in scale; tracked boxes are smoother). | Landmark points are usually more precise than box edges. A driver-monitoring patent calls iris / eye scale steadier than whole-face size but notes glasses trouble. [snippet] https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/12062199 |
| Head turn (yaw) | Width changes little, height almost not. | Shrinks with cos(yaw): about -13 % at 30 degrees. Canon needs a side-face gate and a 1.5x far threshold for it. [S] |
| Nodding (pitch) | Height changes; width steady. | Steady. |
| Talking | Chin moves the box bottom a little (height). | Steady. |

**Advice [I]:** start with whatever the G80 exposes. With a box only, use `w + h` as the default (it halves the effect
of either a turn or a nod); with eye points too, keep the box for the size and use the eye distance only as a check.
The go / no-go test (§5) decides with real jitter numbers.

---

## 4. Other cheap "sticky AF" ideas, ranked

Ranked by visible benefit per code byte for NOVA (about 1,100 B free). Items already in AF-RESEARCH.md are referenced,
not repeated.

| # | Idea | What users see | Cost [I] | Blocker | Basis |
|---|---|---|---|---|---|
| 1 | **Size-change trigger + direction** (stage B) together with sticky 0-byte tables (guard 0x4eae0 = 30) | Refocus starts a few detector updates after the subject moves (about 0.2-0.5 s if the detector runs at 15-30 Hz; unknown) instead of 2-5 s, starts the right way, and no pulsing in between | ~150-250 B incl. median and state | face box; search start / direction word | Canon US9160916, US8970770 [S]; rc19log guard 30 [log] |
| 2 | **Size-stable gate** (stage A): hold W+0x22 while the size is steady | No directed-path pulses on a still face, without the fixed guard's cost on real moves | +30-60 B on top of #1 | face box | US8970770 "not adjusted", Canon threshold [S]; rc18log pulses, rare in rc19log [log] |
| 3 | **Hold on face loss / face-switch hysteresis** | No hunt when the face turns away | see AF-RESEARCH #4 | area winner / face box | AF-RESEARCH #4 |
| 4 | **Coarse jump from size ratio** (stage C) | Lean-in / sit-back pulls become one smooth move | +120-200 B | lens move under AF or the search target word | US8970770 [S]; §2.1 [I] |
| 5 | **Size-bounded search range**: clamp the stock search to `p1 +/- margin` instead of moving the lens ourselves | Searches of about +/-150 units instead of about 1000 | ~60-100 B | search limit words | Sony US8068164 [S]; AF-RESEARCH #8 |
| 6 | **Speed from expansion rate** (tau): pick the AF speed table level from dw/dt so a fast lean gets a fast pull, a slow drift a slow one | Natural-looking pulls | ~40 B (AF speed table is known, 0x50aa0) | face box | time-to-contact literature [S]; Canon "faster while size keeps growing" [S] |
| 7 | **Alpha-beta filter on lens position at lock points** (lead by velocity x latency) | Less lag on a steady walk toward the camera | ~80-120 B | none beyond C | standard tracking filter https://en.wikipedia.org/wiki/Alpha_beta_filter (not fetched); AF-RESEARCH "Predictive tracking" |
| 8 | **Decaying restart threshold** | Ignores blips, fast on lasting change | see AF-RESEARCH #3 | - | Hitachi JP6302679B2 |
| 9 | **Learned (w, p) table per session** instead of one-point ratio | More exact jumps on internal-focus lenses | +60-150 B | C | US2010/0208091 via US8970770 [S] |

Judgement [I]: 1 (and 2) give most of the "sticky and quick" feel for under 300 B. 4 is the owner's idea in full and is
the biggest single gain for lean-in / sit-back, but only after the lens-move-under-AF question is answered. 7 is not
worth it before 4 works: prediction only helps if the measurement lag is the problem, and Fuji / Panasonic notes point
to detection and gating as the bigger wins (AF-RESEARCH §3).

---

## 5. What to find in the G80 firmware first

**Needed, in this order:**
1. **Face box address and layout**: x, y, w, h of the chosen face (and face count, tracking id if any, eye points if
   any), the coordinate scale, and which entry is the AF face.
2. **Update rate and jitter**: how many new results a second (the AF runs at 60 Hz in FHD), how many units the width
   jitters on a still face, how much it lags a real lean.
3. **Start / direction of a search**: which word forces a search now and which sets its first direction (for stage B).
4. **Lens move under continuous AF, or the AF search target / start point** (for stage C). `p_inf` ~ far limit S+0x0c,
   nearest S+0x0e (feat.c focus readout; larger = nearer). Live 30 Dec: 584 / 1563 on one lens, 0 / 5674 on another.
5. Zoom (focal length) word, to reset on zoom.

**Ways to find the face box:**
- **EXIF match (best lead):** take a JPEG of a face with Face/Eye Detection, read FaceDetInfo (tag 0x004e) with
  ExifTool: count, then centre x, centre y, width, height as int16u on a 320-wide scale. Search a RAM dump taken just
  after the shot (the service USB dump path) for that u16 sequence; the live-view struct likely has the same fields, or
  the same box on a different scale (then search for the centre / width ratio). [S for the EXIF layout, I for the rest]
- **Guided-test RAM diff:** the guided test already has timed "Sit back" / "Lean in" cues. Dump a window of RAM (for
  example 0x1d80000..0x1e00000, where the AF structs live) to the card at each cue; keep u16 values that are steady
  within a pose, grow about 1.3-1.6x on the lean-in and return on the sit-back, with a neighbour that grows the same
  (w and h). Then log the candidates at the detector rate.
- **Follow the drawing:** the yellow face frame on the monitor is drawn by the GUI from a box struct. Find the frame
  drawer (a rectangle draw with the face frame colour, called only in face mode) and walk back to its source.
- **Lead in our own logs [log]:** in Face/Eye mode the A line of rc19log (AF area records 0..3, words +0x15c / +0x160)
  does not show the fixed 49-area grid values that records 4..48 show, and changes from clip to clip. These first
  records may be the face-based AF windows. Each file holds only one A line (at the start), so whether they follow a
  lean cannot be read from these logs; logging records 0..3 at every cue is a cheap first check before a RAM hunt.
- Other modding projects: I found no published face-box address for any Panasonic camera, and none for Canon in
  Magic Lantern or CHDK. [search]

**Go / no-go test before any control code [I]:** once a candidate is found, log `w, h, face count, lens position, AF
state` in the existing guided lean-in / sit-back test (AF_LOG build, one extra log line per detector update). Go if:
still-face jitter of the median is under about 3 %, the width follows a lean within about 0.3 s, and the locked lens
positions against the width lie near a straight line through `p_inf`. **Baseline to beat:** rc18log "Soonest + Smaller
steps" followed the lean-in in 2.2 s and the sit-back in 2.9 s, with pulse searches about once a second on a still face.

---

## Sources
- Fotonation, continuous AF from face size: https://patents.google.com/patent/US8970770
- Canon, focus adjustment with a size detector: https://patents.google.com/patent/US9160916 , https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/9124799
- Sony, face AF for moving images: https://patents.google.com/patent/US8068164 , https://data.epo.org/publication-server/rest/v1.2/patents/EP2037320NWA1/document.pdf , https://patents.justia.com/patent/20090073304
- Sony, face-size distance range: https://patents.google.com/patent/US7860386 , https://patents.google.com/patent/US8379138
- Face size / eye interval tables: https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/7733412 , https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/8300139
- Reliability check of face distance: https://patents.google.com/patent/US8520130B2/en
- Size change at two lens positions: https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/9519202
- Eye / iris scale vs face size: https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/12062199 , https://www.mdpi.com/2673-9909/5/3/118
- Time to contact (tau): https://pmc.ncbi.nlm.nih.gov/articles/PMC3390210
- Panasonic EXIF face boxes: https://exiftool.org/TagNames/Panasonic.html
- Newton's lens equation: https://en.wikipedia.org/wiki/Thin_lens#Newton's_equation
- Alpha-beta filter: https://en.wikipedia.org/wiki/Alpha_beta_filter
- NOVA: AF-RESEARCH.md, G80-STATUS.md (rc17log / rc18log), feat.c (Rack focus, focus readout), rc19log round logs
