#!/usr/bin/env python3
"""Test of cfg_look_fix (src/feat.c): the film of a NOVA.CFG survives a new built-in film (Flat-8, G80).
The function is cut out of feat.c between its markers, compiled for the camera's CPU with the firmware's own compiler
(clang + ld.lld on the PATH, no C library needed) and run in unicorn with a small film list.
usage: python test/boot/host_lookcfg.py"""
import os, re, subprocess, sys, tempfile, shutil
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_SP, UC_ARM_REG_LR
HERE = os.path.dirname(os.path.abspath(__file__)); s = open(os.path.join(HERE, '..', '..', 'src', 'feat.c'), encoding='utf-8').read()
fn = re.search(r'/\* lookcfg begin.*?\*/\n(.*?)/\* lookcfg end \*/', s, re.S).group(1)
neq = re.search(r'^static int name_eq\(.*$', s, re.M).group(0)
C = '''typedef struct { const char *name; } look;
char names[8][24]; static look L[9];
static const look *look_get(int i) { L[i].name = names[i - 1]; return &L[i]; }
%s
%s
__attribute__((section(".entry"))) int entry(int idx, const char *name, int nb, int count) { if (idx == -1) return (int)names; return cfg_look_fix(idx, name, nb, count); }
''' % (neq, fn)
BASE = 0x10000
d = tempfile.mkdtemp()
try:
    open(d + '/t.c', 'w').write(C); open(d + '/t.ld', 'w').write('SECTIONS { /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.ARM.attributes) *(.comment) } . = 0x%x; .text : { *(.entry) *(.text*) *(.rodata*) } .data : { *(.data*) *(.bss*) *(COMMON) } }' % BASE)
    subprocess.check_call([shutil.which('clang'), '--target=armv7a-none-eabi', '-mthumb', '-O1', '-ffreestanding', '-fno-pic', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '-Wall', '-c', '-o', d + '/t.o', d + '/t.c'])
    subprocess.check_call([shutil.which('ld.lld'), '-T', d + '/t.ld', '--oformat', 'binary', '-o', d + '/t.bin', d + '/t.o'])
    code = open(d + '/t.bin', 'rb').read()
finally: shutil.rmtree(d, ignore_errors=True)
mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB); mu.mem_map(BASE, 0x10000); mu.mem_map(0x80000, 0x10000); mu.mem_write(BASE, code)
def call(idx, name_addr, nb, count):
    for r, v in ((UC_ARM_REG_R0, idx & 0xffffffff), (UC_ARM_REG_R1, name_addr), (UC_ARM_REG_R2, nb), (UC_ARM_REG_R3, count), (UC_ARM_REG_SP, 0x8f000), (UC_ARM_REG_LR, 0x80001)): mu.reg_write(r, v)
    mu.emu_start(BASE | 1, 0x80000, count=100000); return mu.reg_read(UC_ARM_REG_R0)
NAMES = call(-1, 0, 0, 0); ARG = 0x88000; fail = 0
def films(*t):
    global count; count = len(t)
    for i, n in enumerate(t): mu.mem_write(NAMES + 24 * i, n.encode() + b'\0')
def T(what, idx, name, nb, want):
    global fail; mu.mem_write(ARG, name.encode() + b'\0'); g = call(idx, ARG, nb, count)
    print('%s %s: look=%d lookname="%s" -> %d (want %d)' % ('PASS' if g == want else 'FAIL', what, idx, name, g, want)); fail |= g != want
# today's list: 3 built-in films (the last one is new, as Flat-8), then 2 card looks. Before: 2 built-in films, card looks at 3 and 4
films('Standard', 'V-Log L', 'Flat-8', 'MyLook', 'Other')
T('old file, no film', 0, '', 3, 0)
T('old file, built-in film', 2, '', 3, 2)
T('old file, first card look (was 3)', 3, '', 3, 4)
T('old file, second card look (was 4)', 4, '', 3, 5)
T('new file, the new built-in film', 3, 'Flat-8', 3, 3)
T('new file, card look', 4, 'MyLook', 3, 4)
T('new file, card look moved up (one more built-in film later)', 3, 'MyLook', 3, 4)
T('new file, card look moved down (a look file removed)', 5, 'MyLook', 3, 4)
T('new file, index beyond the list', 9, 'Other', 3, 5)
T('new file, look file gone', 4, 'Gone', 3, 0)
T('new file, name differs in case only', 4, 'MYLOOK', 3, 4)
films('Standard', 'V-Log L', 'Flat-8', 'Same', 'Same')
T('two card looks with one name: the index decides', 5, 'Same', 3, 5)
sys.exit(1 if fail else 0)
