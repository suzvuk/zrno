# SPDX-License-Identifier: GPL-2.0-or-later
"""VHS shot: ARM instruction count of film_vhs_render. The tape's own work
(640 x 480) is the same for every frame; going down to it and back up
grows with the frame. Two sizes (1280 x 960 and 1824 x 1368, a quarter
of L) separate the two, and the L frame (3648 x 2736) is estimated from
them; a little high, as stretching each tape line grows with the width
only. Counts are not
camera time: no cache, bus or scheduling (~1.5 cycles per instruction at
144 MHz is a fair guess). Needs unicorn and capstone."""
import subprocess, sys, os
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_BLOCK
from unicorn.arm_const import *
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
lab = Path(__file__).resolve().parents[1]; d = lab / 'build'; d.mkdir(exist_ok=True)
cc = os.environ.get('CROSS_COMPILE', 'arm-none-eabi-')
subprocess.run([cc + 'gcc', '-O2', '-finline', '-marm', '-mcpu=arm946e-s', '-fno-builtin', '-nostdlib', '-I' + str(lab / 'camera'),
                '-Wl,-Ttext=0x8000', '-Wl,--entry=frame', str(lab / 'tests/vhs_arm_frame.c'), str(lab / 'camera/film_vhs.c'),
                '-lgcc', '-o', str(d / 'vhs-arm.elf')], check=True)
subprocess.run([cc + 'objcopy', '-O', 'binary', str(d / 'vhs-arm.elf'), str(d / 'vhs-arm.bin')], check=True)
nm = subprocess.run([cc + 'nm', '-n', str(d / 'vhs-arm.elf')], capture_output=True, text=True, check=True).stdout
sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
FRAME = 0x1000000


def count(w, h, code):
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM); u.mem_map(0, 0x4000000)
    u.mem_write(0x8000, (d / 'vhs-arm.bin').read_bytes())
    u.mem_write(FRAME, bytes(((i * 37) >> 3) & 255 for i in range(w * 2 * 16)) * (h // 16))
    u.reg_write(UC_ARM_REG_SP, 0xFF0000); u.reg_write(UC_ARM_REG_LR, 0xF00000)
    for r, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), (w, h, FRAME, code)):
        u.reg_write(r, v)
    md = Cs(CS_ARCH_ARM, CS_MODE_ARM); cache = {}; n = [0]
    def blk(m, a, s, c):
        if (a, s) not in cache: cache[(a, s)] = sum(1 for _ in md.disasm(bytes(m.mem_read(a, s)), a))
        n[0] += cache[(a, s)]
    u.hook_add(UC_HOOK_BLOCK, blk); u.emu_start(sym['frame'], 0xF00000)
    return n[0]


CASES = [(0x10020, 'Worn, SP, Natural, Date, US (the defaults)'), (0x22242, 'Chewed, EP, Faded, Date + time, Europe')]
for code, name in CASES:
    a, b = count(1280, 960, code), count(1824, 1368, code)
    per = (b - a) / (1824 * 1368 - 1280 * 960)
    fixed = a - per * 1280 * 960
    total = fixed + per * 3648 * 2736
    print(f'{name}: tape {fixed / 1e6:.0f} M, {per:.1f} instr/pixel; L frame {total / 1e6:.0f} M instr '
          f'(~{total * 1.5 / 144e6:.1f} s at 144 MHz, CPI 1.5, before memory stalls)', flush=True)
