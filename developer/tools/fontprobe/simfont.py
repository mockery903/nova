#!/usr/bin/env python3
"""Outline table of the camera's own font for the PC simulator's G80 build (host/natfont_host.c).

    python -I tools/fontprobe/simfont.py [out]        (run from developer/; default out/sim/camfont.bin)

Decodes every letter NOVA can show (ASCII plus each non-ASCII character in lang/*.txt and src/*.c) with the firmware's own
DigiType engine (fdl_decode.py), from the G80 1.6 image in firmware/preserved/g80_decrypted. Letters the main UI font lacks
come from the camera's language fonts: Hangul from the Korean font, other CJK from the Japanese one, then the Simplified
Chinese one (30 Dec, #5: Simplified-only letters such as 频, so the simulator lays out Chinese help texts as the camera does).
The table is derived from Panasonic's firmware: it stays local (out/ is not committed).

Format (little endian): "NFS1", u32 count, then per letter sorted by code point: u32 cp, u32 nseg, u32 ncoord, f32 advance,
u8 seg[nseg] padded to 4 (VG codes: 0 close, 2 move, 4 line, 10 quad), f32 coord[ncoord]. Font units (1000 per em), y down
(y = 1000 - engine y), pen at x 0."""
import os, sys, glob, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fdl_decode import Font

G80 = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'firmware', 'preserved', 'g80_decrypted') + '/'
OUT = sys.argv[1] if len(sys.argv) > 1 else 'out/sim/camfont.bin'
PB1, OSD = G80 + 'postboot1.plaintext.bin', G80 + 'osdover.plaintext.bin'
FONTS = {'main': Font(PB1, 0x17a600), 'ja': Font(PB1, 0x17a600, (OSD, 0x228fd0)), 'ko': Font(PB1, 0x17a600, (OSD, 0x2a6110)),
         'zhs': Font(PB1, 0x17a600, (OSD, 0x12b4ec))}

cps = set(range(0x20, 0x7f)) | {0xb7, 0xd7, 0x2026, 0x2013, 0x2019, 0xb0}
for p in glob.glob('lang/*.txt') + glob.glob('src/*.c'):
    cps |= {ord(c) for c in open(p, encoding='utf-8', errors='ignore').read() if ord(c) >= 0x80 and ord(c) <= 0xffff}

recs, miss = [], 0
for cp in sorted(cps):
    g = FONTS['main'].glyph(cp)
    if g is None: g = FONTS['ko' if 0xac00 <= cp <= 0xd7a3 or 0x3130 <= cp <= 0x318f else 'ja'].glyph(cp)
    if g is None: g = FONTS['zhs'].glyph(cp)
    if g is None: miss += 1; continue
    seg, co = [], []
    for c in g['contours']:
        for p in c:
            if p[0] == 'M': seg.append(2); co += [p[1], 1000 - p[2]]
            elif p[0] == 'L': seg.append(4); co += [p[1], 1000 - p[2]]
            elif p[0] == 'Q': seg.append(10); co += [p[1], 1000 - p[2], p[3], 1000 - p[4]]
            else: raise SystemExit('segment %r in U+%04X' % (p[0], cp))
        seg.append(0)
    b = struct.pack('<IIIf', cp, len(seg), len(co), float(g['advance'])) + bytes(seg) + b'\0' * (-len(seg) % 4)
    recs.append(b + struct.pack('<%df' % len(co), *co))
os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
open(OUT, 'wb').write(b'NFS1' + struct.pack('<I', len(recs)) + b''.join(recs))
print('%s: %d letters, %d not in the camera fonts' % (OUT, len(recs), miss))
