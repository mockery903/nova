#!/usr/bin/env python3
"""Flat-8: a recording tone curve designed for 8-bit files (G80; a look next to V-Log L).

Idea. A log curve made for 10 bits (V-Log L) uses codes 32..191 of an 8-bit file and gives every stop the same number of
codes, also the stops where sensor noise is many codes wide. Flat-8 spaces its codes by the sensor noise instead and uses
the whole code range.

Noise model (per sensor pixel, x = linear sensor signal, 0 = black, 1 = sensor clip = record input 16384):
    variance(x) = (r / N)^2 + x / N          N = electrons at clip, r = read noise in electrons
A curve whose slope is 1 / sigma(x) has the same noise (in codes) at every level:
    y(x) = (sqrt(a + x) - sqrt(a)) / (sqrt(a + 1) - sqrt(a)),   a = r^2 / N
That is a square root with a linear toe below x ~ a. Defaults N = 20000 e-, r = 4 e- (16 MP 4/3 sensor at base ISO 200,
an assumption, not measured on the G80): a = 0.0008, one code = 2 sqrt(N) / 255 ~ 1.1 sigma, the toe starts about 10 stops
below clip. Higher ISO only has more noise per code, so the base-ISO curve is the strictest case.

Scene range. The tone record's input is the linear sensor signal and both V-Log L (src/vlogluts.h vlog_rec) and Flat-8
reach their top code at x = 1, so Flat-8 clips exactly where NOVA's V-Log L clips. Fitting vlog_rec against Panasonic's
V-Log formula gives the reflectance at clip (printed, ~4.1): this ties a Flat-8 code to a V-Log L code at the same exposure.

Record. 42 bytes as the firmware's gamma records (lut3d.c tone_install): 28 segments, widths 2^n from the standard layout
(kept: every camera curve and every NOVA look uses it), 28 increments in units of half an 8-bit code. The increments are
fitted (minimax, then least squares) and the remaining error is printed. Decode LUTs use the fitted record, not the formula.

Outputs (default paths):
    src/flat8.h                       flat8_rec[42], flat8_preview[256], flat8_view709[256] (reference tables; the firmware
                                      itself only needs the record, which sits in the looks.c row)
    src/looks.c, src/filmdb.c         the Flat-8 rows (G80 only), between markers; run again after mklooks.py / mkfilms.py
    ../docs/luts/*.cube               Flat-8 -> V-Log L (V-Gamut), Flat-8 -> V-Log L (709 colour), Flat-8 -> Rec.709 (33^3)
    ../docs/luts/FLAT8709.CUB         Flat-8 -> Rec.709, 17^3, 8.3 name: for a:\\LUTS\\ on the card (View Assist)

usage: python gen/mkflat8.py [--nsat 20000] [--read 4] [--lo 0] [--hi 255] [--sat 80] [--size 33] [--check] [--no-write]
  --sat        chroma gain of Flat-8's colour family in % of the camera's Standard family (default 80: keeps a clipped
               channel inside 0..255 after the camera's chroma stage; measured on the G80, see the comment at the row)
  --lo / --hi  bottom and top 8-bit code of the curve (default full range 0..255; e.g. --lo 16 --hi 235 if recordings turn
               out to clip outside 16..235). A record always starts at 0, so with --lo > 0 the first segment ramps 0 -> lo.
  --check      exit 1 if the committed outputs differ from what would be written
"""
import argparse, math, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.join(HERE, '..', 'src'); LUTDIR = os.path.join(HERE, '..', '..', 'docs', 'luts')
LAYOUT = [6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 10, 11, 12, 12]
XS = [0]
for n in LAYOUT: XS.append(XS[-1] + (1 << n))             # knots, record input units (16384 = sensor clip; the layout ends at 16512)
CLIP = 16384
NAME = 'Flat-8'; DESC = 'Less banding in bright areas. Grade with Flat-8 LUT'


def rec_knots(rec):                                       # -> ys in units of half a code (2 units = one 8-bit code)
    ys = [0]
    for i in range(28):
        assert (rec[i // 2] >> (4 * (i & 1))) & 15 == LAYOUT[i], 'record is not in the standard layout'
        ys.append(ys[-1] + rec[14 + i])
    return ys
def curve_at(ys, x):                                      # x in record input units -> 8-bit code (float, not clipped)
    x = max(0.0, min(float(XS[-1]), x))
    for i in range(28):
        if x <= XS[i + 1]: return (ys[i] + (ys[i + 1] - ys[i]) * (x - XS[i]) / (XS[i + 1] - XS[i])) / 2.0
def curve_inv(ys, code):                                  # 8-bit code -> x in record input units (clipped to 0..CLIP)
    u = 2.0 * code
    if u <= 0: return 0.0
    for i in range(28):
        if u <= ys[i + 1] and ys[i + 1] > ys[i]: return min(float(CLIP), XS[i] + (u - ys[i]) * (XS[i + 1] - XS[i]) / (ys[i + 1] - ys[i]))
    return float(CLIP)
def c_array(name, src):
    m = re.search(name + r'\[\d+\]\s*=\s*\{([0-9,\s]+)\}', src); assert m, name
    return [int(v) for v in m.group(1).split(',')]
def vlog(x): return 5.6 * x + 0.125 if x < 0.01 else 0.241514 * math.log10(x + 0.00873) + 0.598206   # Panasonic V-Log, reflectance -> 0..1


def flat8(x, a, lo, hi):                                  # x = 0..1 (and a little above) -> 8-bit code
    return lo + (hi - lo) * (math.sqrt(a + max(0.0, x)) - math.sqrt(a)) / (math.sqrt(a + 1) - math.sqrt(a))
def fit_record(f):
    """28 increments (u8, half codes) on the standard layout that follow f(x) (x in record units -> code) over 0..CLIP."""
    samp = [CLIP * k / 4096.0 for k in range(4097)]; tgt = [f(x) for x in samp]
    def err(ys):
        e = [curve_at(ys, x) - t for x, t in zip(samp, tgt)]
        return (round(max(abs(v) for v in e), 6), sum(v * v for v in e))
    ys = [0] + [max(0, int(round(2 * f(x)))) for x in XS[1:]]
    for i in range(1, 29): ys[i] = max(ys[i], ys[i - 1])
    best = err(ys); improved = True
    while improved:
        improved = False
        for i in range(1, 29):
            for d in (-2, -1, 1, 2):
                t = ys[:]; t[i] += d
                if t[i] < t[i - 1] or (i < 28 and t[i] > t[i + 1]) or t[i] - t[i - 1] > 255 or (i < 28 and t[i + 1] - t[i] > 255): continue
                e = err(t)
                if e < best: best, ys, improved = e, t, True
    rec = [0] * 14
    for i, n in enumerate(LAYOUT): rec[i // 2] |= n << (4 * (i & 1))
    rec += [ys[i + 1] - ys[i] for i in range(28)]
    assert rec_knots(rec) == ys and all(0 <= v <= 255 for v in rec)
    e = [curve_at(ys, x) - t for x, t in zip(samp, tgt)]
    return rec, max(abs(v) for v in e), math.sqrt(sum(v * v for v in e) / len(e))


def primaries_matrix(xy, white=(0.3127, 0.3290)):        # RGB -> XYZ
    def col(x, y): return [x / y, 1.0, (1 - x - y) / y]
    M = [col(*p) for p in xy]; W = col(*white)
    A = [[M[j][i] for j in range(3)] for i in range(3)]
    def det(m): return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])
    D = det(A); S = []
    for k in range(3):
        B = [r[:] for r in A]
        for i in range(3): B[i][k] = W[i]
        S.append(det(B) / D)
    return [[A[i][j] * S[j] for j in range(3)] for i in range(3)]
def inv3(m):
    a, b, c = m[0]; d, e, f = m[1]; g, h, i = m[2]
    D = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    return [[(e * i - f * h) / D, (c * h - b * i) / D, (b * f - c * e) / D], [(f * g - d * i) / D, (a * i - c * g) / D, (c * d - a * f) / D], [(d * h - e * g) / D, (b * g - a * h) / D, (a * e - b * d) / D]]
def mul3(a, b): return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
M709 = primaries_matrix([(0.64, 0.33), (0.30, 0.60), (0.15, 0.06)])
MVG = primaries_matrix([(0.730, 0.280), (0.165, 0.840), (0.100, -0.030)])     # V-Gamut
M709_TO_VG = mul3(inv3(MVG), M709)


def cube_text(title, n, fn):
    out = ['TITLE "%s"' % title, '# generated by developer/gen/mkflat8.py (NOVA). Input: Flat-8 code values, full range (0-255 = 0.0-1.0)',
           'LUT_3D_SIZE %d' % n, 'DOMAIN_MIN 0.0 0.0 0.0', 'DOMAIN_MAX 1.0 1.0 1.0']
    ax = [i / (n - 1) for i in range(n)]
    for b in ax:
        for g in ax:
            for r in ax: out.append('%.6f %.6f %.6f' % tuple(min(1.0, max(0.0, v)) for v in fn(r, g, b)))
    return '\n'.join(out) + '\n'
def interp_err(n, f1):                                    # worst error (8-bit codes) of an n-point table of the 1D curve f1, linear interpolation
    t = [f1(i / (n - 1)) for i in range(n)]; w = 0.0
    for k in range(2041):
        c = k / 2040.0; p = c * (n - 1); i = min(n - 2, int(p)); w = max(w, abs(t[i] + (t[i + 1] - t[i]) * (p - i) - f1(c)))
    return w * 255


def put(path, text, check, changed):
    old = None; nl = '\n'
    if os.path.exists(path):
        raw = open(path, newline='').read(); old = raw.replace('\r\n', '\n'); nl = '\r\n' if '\r\n' in raw else '\n'   # keep the checkout's line ends
    if old == text: return
    changed.append(os.path.relpath(path, os.path.join(HERE, '..', '..')))
    if not check: os.makedirs(os.path.dirname(path), exist_ok=True); open(path, 'w', newline=nl).write(text)
def patch(src, tag, body, anchor_re, count_re, count_name, base_count=None):
    """Put `body` (G80 only) before the array's closing line and make its count model-conditional. Idempotent."""
    b0, b1 = '/* flat8:%s begin (gen/mkflat8.py) */' % tag, '/* flat8:%s end */' % tag
    src = re.sub(re.escape(b0) + r'.*?' + re.escape(b1) + r'\n', '', src, flags=re.S)
    src = re.sub(r'#ifdef NOVA_G80\n(%s)\d+;\n#else\n(%s\d+;)\n#endif\n' % (count_re, count_re), r'\2\n', src)   # back to the generator's form
    m = re.search(r'^%s(\d+);$' % count_re, src, re.M); assert m, 'count line not found: ' + count_name
    n = int(m.group(1))
    src = src[:m.start()] + '#ifdef NOVA_G80\n%s%d;\n#else\n%s%d;\n#endif' % (m.group(0)[:m.start(1) - m.start()], n + 1, m.group(0)[:m.start(1) - m.start()], n) + src[m.end():]
    a = re.search(anchor_re, src, re.M); assert a, 'array end not found: ' + tag
    block = '%s\n#ifdef NOVA_G80\n%s\n#endif\n%s\n' % (b0, body, b1)
    return src[:a.start()] + block + src[a.start():]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--nsat', type=float, default=20000.0, help='electrons at sensor clip (base ISO)')
    ap.add_argument('--read', type=float, default=4.0, help='read noise, electrons')
    ap.add_argument('--lo', type=float, default=0.0); ap.add_argument('--hi', type=float, default=255.0)
    ap.add_argument('--sat', type=float, default=80.0, help='chroma gain of the Flat-8 colour family, %% of the Standard family')
    ap.add_argument('--size', type=int, default=33, help='nodes per axis of the PC .cube files')
    ap.add_argument('--check', action='store_true'); ap.add_argument('--no-write', action='store_true')
    A = ap.parse_args(); check = A.check or A.no_write
    a = A.read ** 2 / A.nsat
    f = lambda x: flat8(x / CLIP, a, A.lo, A.hi)
    rec, emax, erms = fit_record(f); ys = rec_knots(rec)

    vsrc = open(os.path.join(SRC, 'vlogluts.h')).read(); lsrc = open(os.path.join(SRC, 'looks.c')).read()
    vys = rec_knots(c_array('vlog_rec', vsrc)); sys_ = rec_knots(c_array('rec_standard', lsrc))
    vl8 = lambda x: 32 + 0.875 * curve_at(vys, x)          # NOVA's V-Log L in the file: record, then the companion LUT's lift (Y' = 32 + 0.875 Y)
    # reflectance at sensor clip: fit Panasonic's formula to the record
    S = min((max(abs(vl8(XS[i]) - 255 * vlog(k * 0.005 * XS[i] / CLIP)) for i in range(1, 28)), k * 0.005) for k in range(200, 2000))
    refl, vfit = S[1], S[0]
    grey = 0.18 / refl                                     # x of an 18 % grey exposed for V-Log L

    print('Flat-8  a = r^2/N = %.6f (N = %g e-, r = %g e-), codes %g..%g, chroma gain %g %%' % (a, A.nsat, A.read, A.lo, A.hi, A.sat))
    print('  one code = %.2f sigma of one sensor pixel at base ISO (upper range)' % (2 * math.sqrt(A.nsat) * (math.sqrt(a + 1) - math.sqrt(a)) / (A.hi - A.lo)))
    print('  record: %s' % ','.join(map(str, rec)))
    print('  fit error against the formula over 0..clip: max %.2f code, rms %.2f code' % (emax, erms))
    print('V-Log L record against Panasonic formula: reflectance at sensor clip = %.2f (max deviation %.2f code); 18 %% grey at x = %.4f = %.2f stops below clip' % (refl, vfit, grey, -math.log2(grey)))
    print('codes per stop (8-bit file). Stops are counted down from sensor clip; V-Log L = NOVA record + lift; Standard = camera curve')
    print('  stop below clip   Flat-8   V-Log L   Standard   Flat-8 / V-Log L')
    rows = []
    for s in range(12):
        x1, x0 = CLIP * 2.0 ** -s, CLIP * 2.0 ** -(s + 1)
        r = (curve_at(ys, x1) - curve_at(ys, x0), vl8(x1) - vl8(x0), min(255.0, curve_at(sys_, x1)) - min(255.0, curve_at(sys_, x0)))
        rows.append(r); print('  %2d..%-2d            %6.1f   %6.1f    %6.1f      %.2f%s' % (s, s + 1, r[0], r[1], r[2], r[0] / r[1], '   <- 18 % grey (V-Log L exposure)' if x0 < CLIP * grey <= x1 else ''))
    tf, tv = curve_at(ys, CLIP) - curve_at(ys, 0), vl8(CLIP) - vl8(0)
    print('  codes used: Flat-8 %.0f..%.0f (%.0f), V-Log L %.0f..%.0f (%.0f): ratio %.2f' % (curve_at(ys, 0), curve_at(ys, CLIP), tf, vl8(0), vl8(CLIP), tv, tf / tv))
    cross = next((s for s, r in enumerate(rows) if r[0] < r[1]), None)
    print('  Flat-8 has more codes per stop than V-Log L in the top %s stops, fewer below' % cross)

    # ---- tables ----
    srgb = lambda c: (c / 255.0) / 12.92 if c / 255.0 <= 0.04045 else ((c / 255.0 + 0.055) / 1.055) ** 2.4
    prev = [max(0, min(255, int(round(curve_at(ys, CLIP * srgb(c) * 2 ** (-5 / 3) / refl))))) for c in range(256)]   # as vlog_preview: chart patch at -1 2/3 EV
    to709_1 = lambda c: min(255.0, curve_at(sys_, curve_inv(ys, c * 255.0))) / 255.0      # Flat-8 code (0..1) -> the camera's Standard curve
    def vl_1(c, gamut):
        return vlog(refl * curve_inv(ys, c * 255.0) / CLIP)
    view = [int(round(255 * to709_1(c / 255.0))) for c in range(256)]
    hdr = ['/* generated by gen/mkflat8.py: Flat-8, the 8-bit recording curve (noise model a = %.6f, codes %g..%g).' % (a, A.lo, A.hi),
           ' * flat8_rec = the record of the "Flat-8" row in looks.c. flat8_preview: chart code (sRGB) -> Flat-8 code for that scene',
           ' * at -1 2/3 EV (as vlog_preview). flat8_view709: Flat-8 code -> Rec.709 code (the camera\'s Standard curve). The two',
           ' * tables are reference data: nothing in the payload includes this file today (View Assist uses a:\\LUTS\\FLAT8709.CUB). */',
           'static const unsigned char flat8_rec[42] = {%s};' % ','.join(map(str, rec)),
           'static const unsigned char flat8_preview[256] = {%s};' % ','.join(map(str, prev)),
           'static const unsigned char flat8_view709[256] = {%s};' % ','.join(map(str, view))]
    changed = []
    put(os.path.join(SRC, 'flat8.h'), '\n'.join(hdr) + '\n', check, changed)

    # ---- looks.c / filmdb.c rows (G80 only: the GX80 payload has no room) ----
    m = re.search(r'^ \{"V-Log L \(709 colour\)",.*?\{[0-9,]+\},(.*)\},$', lsrc, re.M); assert m, 'V-Log L (709 colour) row not found in looks.c'
    # colour: the family of V-Log L (709 colour) = the camera's Standard family, with its 8 global chroma gains (2 x 4 u16,
    # 128 = 1.0) scaled by --sat. The camera applies them after the tone curve, on Y/Cb/Cr. They are tuned for the Standard
    # curve; Flat-8 has 2-3x its contrast in the top stops, so the same gains push a clipped channel past 255 (camera test
    # 30 Dec, warm light: file R up to 288 after Y/Cb/Cr -> RGB, overshoot (R-Y)/(255-Y) median 1.09, p95 1.17).
    fm = re.match(r'(fam_\d+),(.*)$', m.group(1)); assert fm, 'V-Log L (709 colour) has no colour family'
    fam = c_array(fm.group(1), lsrc); assert len(fam) == 144
    for j in range(8):
        v = min(255, int(round((fam[2 * j] | fam[2 * j + 1] << 8) * A.sat / 100.0))); fam[2 * j], fam[2 * j + 1] = v & 255, v >> 8
    row = ' {"%s","%s",{%s},(const unsigned char[144]){%s},%s},' % (NAME, DESC, ','.join(map(str, rec)), ','.join(map(str, fam)), fm.group(2))
    put(os.path.join(SRC, 'looks.c'), patch(lsrc, 'look', row, r'^\};\n(?=#ifdef NOVA_G80\nconst int n_looks=|const int n_looks=)', r'const int n_looks=', 'n_looks'), check, changed)
    fsrc = open(os.path.join(SRC, 'filmdb.c')).read()
    frow = ' {"%s","NOVA LAB","%s","%s","8-BIT","Formula",200,5,1,1,3,3,0,2,0,{{0,26},{0,26},{2,190},{0,238},{0,238}},"NOVA LAB","FLAT-8","F8","8-BIT  FULL RANGE"},' % (NAME, NAME, DESC)
    put(os.path.join(SRC, 'filmdb.c'), patch(fsrc, 'film', frow, r'^\};\n(?=#ifdef NOVA_G80\nconst int n_filmdb = |const int n_filmdb = )', r'const int n_filmdb = ', 'n_filmdb'), check, changed)

    # ---- .cube files ----
    def f_vg(r, g, b):
        lin = [refl * curve_inv(ys, c * 255.0) / CLIP for c in (r, g, b)]
        return [vlog(max(0.0, sum(M709_TO_VG[i][j] * lin[j] for j in range(3)))) for i in range(3)]
    f_v709 = lambda r, g, b: [vl_1(c, 0) for c in (r, g, b)]
    f_709 = lambda r, g, b: [to709_1(c) for c in (r, g, b)]
    n = A.size
    print('.cube: %d^3 nodes; worst interpolation error of the tone curve: to V-Log L %.2f code, to Rec.709 %.2f code (17^3 card file: %.2f)' % (n, interp_err(n, lambda c: vl_1(c, 0)), interp_err(n, to709_1), interp_err(17, to709_1)))
    put(os.path.join(LUTDIR, 'Flat8_to_VLogL_VGamut.cube'), cube_text('Flat-8 to V-Log L / V-Gamut', n, f_vg), check, changed)
    put(os.path.join(LUTDIR, 'Flat8_to_VLogL_709colour.cube'), cube_text('Flat-8 to V-Log L curve, Rec.709 colour', n, f_v709), check, changed)
    put(os.path.join(LUTDIR, 'Flat8_to_Rec709.cube'), cube_text('Flat-8 to Rec.709', n, f_709), check, changed)
    put(os.path.join(LUTDIR, 'FLAT8709.CUB'), cube_text('Flat-8 to Rec.709', 17, f_709), check, changed)
    if changed: print(('would change: ' if check else 'wrote: ') + ', '.join(changed))
    else: print('outputs up to date')
    if A.check and changed: sys.exit(1)


if __name__ == '__main__':
    main()
