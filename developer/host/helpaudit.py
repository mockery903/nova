#!/usr/bin/env python3
"""G80 help-box audit (30 Dec 2026, issue #5): lays out every NOVA help text in every language with the S9 menu's own
code (s9menu.c help_fit) in the PC simulator, and fails when one does not fit the help box even at the smallest size.
A text that fits only in the wide box or at a smaller size is listed, not failed. Run before every G80 release.

    python3 host/helpaudit.py            (run from developer/; on Windows without a C compiler it uses WSL)

Needs out/NOVALANG_G80.BIN (python3 gen/mklang.py --g80) and out/sim/camfont.bin (tools/fontprobe/simfont.py, from the
G80 firmware image; also has the Chinese / Japanese / Korean letters). Without the font table the simulator measures
the Latin texts in Barlow and the CJK ones not at all: the audit then says so and fails."""
import os, sys, shutil, subprocess
MOD = os.path.abspath(os.path.dirname(os.path.abspath(__file__)) + '/..'); os.chdir(MOD)
WSL = [] if shutil.which('cc') else ['wsl', '-e']
SRC = ('host/sim.c host/nm_mock.c src/gfx.c src/menu.c src/pages.c src/feat.c src/looks.c src/assets.c src/lut3d.c src/cube.c '
       'src/opengate.c src/ui.c src/can.c src/filmdb.c src/lutc.c src/g9menu.c src/s9menu.c src/i18n.c '
       'host/g80_stubs.c src/model_ui.c src/assets_g80.c src/evfont.c src/presets.c').split()
for f in ('out/NOVALANG_G80.BIN', 'out/sim/camfont.bin'):
    if not os.path.exists(f): sys.exit('helpaudit: %s missing (see the comment at the top)' % f)
SIM = 'host/sim_g80_audit'
subprocess.run(WSL + ['cc', '-O2', '-w', '-DCUBE_HOST', '-DNOVA_G80', '-Isdk', '-fno-pie', '-no-pie', '-o', SIM] + SRC, check=True)
os.makedirs('out/sim/helpaudit', exist_ok=True)
# Latin / Cyrillic / Greek: chosen by hand (Zl, i18n.c LANGS[] 1..19); ja / zhs / zht / ko / vi: through the camera
# language byte (c<n>) with the camera's language font loaded (SIMLFONT, natfont.c)
RUNS = [('Zl%d' % i, '0', i) for i in range(1, 20)] + [('c0', '1', 20), ('c6', '2', 21), ('c7', '3', 22), ('c13', '4', 23), ('c25', '0', 24)]   # (script, font, LANGS[] index expected)
env = dict(os.environ, NOVALANG='out/NOVALANG_G80.BIN', CAMFONT='out/sim/camfont.bin')
bad = 0
for lang, lf, want in RUNS:
    env['SIMLFONT'] = lf
    if WSL: env['WSLENV'] = 'NOVALANG:CAMFONT:SIMLFONT'      # relative paths: no /p
    r = subprocess.run(WSL + [SIM, 'out/sim/helpaudit', '%s b5 E1 H O Za' % lang], env=env, capture_output=True, text=True)
    lines = [l for l in r.stdout.splitlines() if l.startswith(('HELP CUT', 'help audit'))]
    print('%-5s %s' % (lang, '\n      '.join(lines) or '(no audit output)'))
    if r.returncode or not lines or ('language %d,' % want) not in lines[-1]: bad += 1   # cut, or the language did not load
os.remove(SIM) if os.path.exists(SIM) else None
print('helpaudit: %s' % ('FAIL (%d languages)' % bad if bad else 'all help texts fit'))
sys.exit(1 if bad else 0)
