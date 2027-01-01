#!/usr/bin/env python3
"""fprobe_diff.py -- rank RAM words that look like the live face box, from the Face probe (test) snapshots.

The AF_LOG test build's row "Face probe (test)" (developer/src/aflog.c, fpr_*) writes a:\\FPRB01.BIN .. FPRB06.BIN:
a 64-byte header and the same RAM windows in every file. Poses: 1 sit back, 2 lean in, 3 sit back, 4 lean in,
5 head turned left, 6 face covered (face lost).

Header (little-endian u32 words): 0 "FPRB", 1 version (1), 2 snapshot 1..6, 3 tick (ms), 4 lens position 0x20bad4e |
true lens position G+0x4e6 << 16, 5 M+0 | G+0x660 << 8 | G+0x62c << 16 | focus mode << 24, 6 S+0x44 | S+0x4a << 16,
7 window count n, 8.. n x (start, length). The windows follow in that order.

Lists:
  size      u16 / u8 / s16 whose values are steady within a pose, differ between sit back (1, 3) and lean in (2, 4)
            with no overlap, and whose lean-in / sit-back ratio is 1.15 .. 2.0 (a face box grows when the face comes
            nearer). Bonus: part of 4 adjacent halfwords (x, y, w, h or centre x, centre y, w, h) with two size words,
            a width / height pair of similar ratio and a plausible aspect, a centre that stays put, a change in pose 5
            (head turn), and 0 / all ones / a large change in pose 6 (face lost).
  inverse   the same with the ratio 0.5 .. 0.87 (a word that shrinks when the face comes nearer; distance-like).
  lost      small steady values (1 .. 8) in poses 1..5 that become 0 in pose 6 (face count / valid flag), ranked by
            how close they are to a size word.

Usage: python fprobe_diff.py DIR [--top N]      (DIR holds FPRB01.BIN .. FPRB06.BIN)
       python fprobe_diff.py F1 F2 F3 F4 F5 F6 [--top N]
Python 3, standard library only.
"""
import os, struct, sys
from array import array

POSE = {1: "sit back", 2: "lean in", 3: "sit back", 4: "lean in", 5: "head left", 6: "face covered"}


def load(path):
    b = open(path, "rb").read()
    h = struct.unpack_from("<16I", b, 0)
    if h[0] != 0x42525046:
        sys.exit(f"{path}: not an FPRB file")
    n = h[7]
    win = [(h[8 + 2 * i], h[9 + 2 * i]) for i in range(n)]
    regs, o = [], 64
    for a, ln in win:
        if o + ln > len(b):
            sys.exit(f"{path}: short file (window {a:#x} incomplete)")
        regs.append((a, b[o:o + ln]))
        o += ln
    return {"idx": h[2], "tick": h[3], "lens": h[4] & 0xffff, "pos": h[4] >> 16, "mst": h[5] & 0xff,
            "phase": h[5] >> 8 & 0xff, "req": h[5] >> 16 & 0xff, "mode": h[5] >> 24, "sel": h[6] & 0xffff,
            "tgt": h[6] >> 16, "win": win, "regs": regs, "path": path}


def steady(a, b):
    hi, lo = max(a, b), min(a, b)
    return hi - lo <= 0.08 * hi + 1


def size_test(v, lo_r, hi_r, floor=8):
    """v = values of snapshots 1..6 (index 0..5). Returns (ratio, margin) or None."""
    s1, l2, s3, l4 = v[0], v[1], v[2], v[3]
    if not (steady(s1, s3) and steady(l2, l4)):
        return None
    sm, lm = (s1 + s3) / 2, (l2 + l4) / 2
    if sm < floor or lm < floor:
        return None
    r = lm / sm
    if not (lo_r <= r <= hi_r):
        return None
    if r > 1:
        if min(l2, l4) <= max(s1, s3):
            return None
        margin = (min(l2, l4) - max(s1, s3)) / sm
    else:
        if max(l2, l4) >= min(s1, s3):
            return None
        margin = (min(s1, s3) - max(l2, l4)) / sm
    return r, margin


def lost_flag(v, allones):
    v6, sm, lm = v[5], (v[0] + v[2]) / 2, (v[1] + v[3]) / 2
    if v6 == 0 or v6 == allones:
        return "lost->%s" % ("0" if v6 == 0 else "ff")
    ref = max(sm, lm)
    if ref and abs(v6 - sm) > 0.3 * ref and abs(v6 - lm) > 0.3 * ref:
        return "lost->changed"
    return ""


def main(argv):
    top = 60
    if "--top" in argv:
        i = argv.index("--top"); top = int(argv[i + 1]); del argv[i:i + 2]
    if len(argv) == 1 and os.path.isdir(argv[0]):
        files = [os.path.join(argv[0], "FPRB%02d.BIN" % k) for k in range(1, 7)]
    elif len(argv) == 6:
        files = argv
    else:
        sys.exit(__doc__)
    snaps = [load(f) for f in files]
    snaps.sort(key=lambda s: s["idx"])
    if [s["idx"] for s in snaps] != [1, 2, 3, 4, 5, 6]:
        sys.exit("need snapshots 1..6, got %s" % [s["idx"] for s in snaps])
    if any(s["win"] != snaps[0]["win"] for s in snaps):
        sys.exit("the files cover different windows: no diff possible")
    print("snapshot  pose          tick      lens 0x20bad4e  pos G+0x4e6  M+0  phase  req  mode  sel  target")
    for s in snaps:
        print("%8d  %-12s %8d  %14d  %11d  %3d  %5d  %3d  %4d  %3d  %6d" % (s["idx"], POSE[s["idx"]], s["tick"], s["lens"],
              s["pos"], s["mst"], s["phase"], s["req"], s["mode"], s["sel"], s["tgt"]))
    print("windows: " + ", ".join("%#x..%#x" % (a, a + n) for a, n in snaps[0]["win"]))

    size, inv, flags, f16 = {}, {}, [], set()
    for ri, (base, _) in enumerate(snaps[0]["regs"]):
        data = [s["regs"][ri][1] for s in snaps]
        hw = [array("H", d[:len(d) & ~1]) for d in data]
        if sys.byteorder != "little":
            for a in hw:
                a.byteswap()
        n = len(hw[0])
        for i in range(n):
            v = [hw[k][i] for k in range(6)]
            if v[0] == v[1] == v[2] == v[3]:
                if 1 <= v[0] <= 8 and v[4] == v[0] and v[5] == 0:
                    flags.append((base + 2 * i, "u16", v)); f16.add(base + 2 * i)
                continue
            addr = base + 2 * i
            t = size_test(v, 1.15, 2.0)
            if t:
                size[addr] = ("u16", v, t); continue
            t = size_test(v, 0.5, 0.87)
            if t:
                inv[addr] = ("u16", v, t); continue
            sv = [x - 0x10000 if x >= 0x8000 else x for x in v]
            if all(x < 0 for x in sv[:4]):
                t = size_test([-x for x in sv], 1.15, 2.0) or size_test([-x for x in sv], 0.5, 0.87)
                if t:
                    (size if t[0] > 1 else inv)[addr] = ("s16", sv, t)
        for k in range(len(data[0])):
            v = [d[k] for d in data]
            if v[0] == v[1] == v[2] == v[3]:
                if 1 <= v[0] <= 8 and v[4] == v[0] and v[5] == 0 and ((base + k) & ~1) not in f16:
                    flags.append((base + k, "u8", v))
                continue
            a = base + k
            if (a & ~1) in size or (a & ~1) in inv:
                continue                                         # part of a u16 hit already
            t = size_test(v, 1.15, 2.0)
            if t:
                size[a] = ("u8", v, t); continue
            t = size_test(v, 0.5, 0.87)
            if t:
                inv[a] = ("u8", v, t)

    def hw_at(a):
        for ri, (base, d) in enumerate(snaps[0]["regs"]):
            if base <= a and a + 2 <= base + len(d):
                return [struct.unpack_from("<H", s["regs"][ri][1], a - base)[0] for s in snaps]
        return None

    def group_info(a):
        """best 4-halfword window containing u16 at a: (bonus, label)"""
        best = (0, "")
        for g in (a - 6, a - 4, a - 2, a):
            w = [hw_at(g + 2 * j) for j in range(4)]
            if any(x is None for x in w) or any(0 in x[:4] for x in w):
                continue
            c = [(g + 2 * j) in size and size[g + 2 * j][0] == "u16" for j in range(4)]
            if sum(c) < 2:
                continue
            bonus, lab = 5, "group@%#x" % g
            m = lambda x: ((x[0] + x[2]) / 2, (x[1] + x[3]) / 2)         # sit mean, lean mean
            if c[2] and c[3]:
                (ws, wl), (hs, hl) = m(w[2]), m(w[3])
                if abs(wl / ws - hl / hs) <= 0.12 * (wl / ws):
                    bonus += 3; lab += " w/h ratios match"
                if 0.6 <= ws / hs <= 1.7:
                    bonus += 3; lab += " aspect %.2f" % (ws / hs)
                (xs, xl), (ys, yl) = m(w[0]), m(w[1])
                if abs((xs + ws / 2) - (xl + wl / 2)) <= 0.1 * wl and abs((ys + hs / 2) - (yl + hl / 2)) <= 0.1 * hl:
                    bonus += 4; lab += " x,y,w,h (centre stays)"
                elif abs(xs - xl) <= 0.1 * wl and abs(ys - yl) <= 0.1 * hl:
                    bonus += 4; lab += " cx,cy,w,h"
                if abs(w[0][4] - xs) > 0.03 * max(xs, 1) and steady(w[2][4], w[2][0]):
                    bonus += 2; lab += " x moves on head turn"
            if bonus > best[0]:
                best = (bonus, lab)
        return best

    rows = []
    for d, kind, base in ((size, "size", 10), (inv, "inverse", 4)):
        for a, (ty, v, (r, margin)) in d.items():
            sc, notes = base + min(3, margin * 10), []
            if ty == "u16" and kind == "size":
                gb, gl = group_info(a)
                sc += gb
                if gl:
                    notes.append(gl)
            lf = lost_flag(v, 0xff if ty == "u8" else 0xffff)
            if lf:
                sc += 4; notes.append(lf)
            rows.append((sc, a, ty, kind, v, r, " ".join(notes)))
    rows.sort(key=lambda x: -x[0])
    print("\n%d size candidates (ratio 1.15..2.0), %d inverse (0.5..0.87), %d lost flags" % (len(size), len(inv), len(flags)))
    print("\nrank  score  address    type  kind     s1 sit  s2 lean  s3 sit  s4 lean  s5 turn  s6 lost  ratio  notes")
    for n, (sc, a, ty, kind, v, r, nt) in enumerate(rows[:top], 1):
        print("%4d  %5.1f  %#09x  %-4s  %-7s  %6d  %7d  %6d  %7d  %7d  %7d  %5.2f  %s" % (n, sc, a, ty, kind, *v, r, nt))
    hits = sorted(size) or [0]
    def near(a):
        return min(abs(a - h) for h in hits)
    flags.sort(key=lambda f: near(f[0]))
    print("\nlost flags (steady 1..8 in poses 1-5, 0 in pose 6), nearest to a size word first:")
    for a, ty, v in flags[:top // 2]:
        print("  %#09x  %-4s  %s  (%d bytes from a size word)" % (a, ty, v, near(a)))


if __name__ == "__main__":
    main(sys.argv[1:])
