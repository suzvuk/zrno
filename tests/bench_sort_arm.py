# SPDX-License-Identifier: GPL-2.0-or-later
"""Sort shot: ARM instruction count of film_sort_render on parts of an L
frame (3648 x 2736) of a photo-like test pattern (soft waves of light,
fine noise, slowly turning colour). Rows: strips of full-width rows, two
heights to separate setup from the per-row cost. Columns: full-height
strips, two widths. Counts are not camera time: no cache, bus or
scheduling (~1.5 cycles per instruction at 144 MHz is a fair guess).
Needs unicorn and capstone (pip install unicorn capstone)."""
import math, random, subprocess, sys
from pathlib import Path
import os
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_BLOCK
from unicorn.arm_const import *
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
lab = Path(__file__).resolve().parents[1]; d = lab / 'build'; d.mkdir(exist_ok=True)
cc = os.environ.get('CROSS_COMPILE', 'arm-none-eabi-')
subprocess.run([cc + 'gcc', '-O2', '-finline', '-marm', '-mcpu=arm946e-s', '-fno-builtin', '-nostdlib', '-I' + str(lab / 'camera'),
                '-Wl,-Ttext=0x8000', '-Wl,--entry=strip', str(lab / 'tests/sort_arm_frame.c'), str(lab / 'camera/film_sort.c'),
                '-lgcc', '-o', str(d / 'sort-arm.elf')], check=True)
subprocess.run([cc + 'objcopy', '-O', 'binary', str(d / 'sort-arm.elf'), str(d / 'sort-arm.bin')], check=True)
nm = subprocess.run([cc + 'nm', '-n', str(d / 'sort-arm.elf')], capture_output=True, text=True, check=True).stdout
sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
FRAME = 0x1000000
W, H = 3648, 2736


def pattern(width, rows, x0=0):
    rnd = random.Random(7)
    out = bytearray(width * 2 * rows)
    for y in range(rows):
        for x in range(0, width, 2):
            gx = x + x0
            Y = 128 + 90 * math.sin(gx / 310 + y / 170) * math.cos(y / 260 - gx / 900) + rnd.randint(-6, 6)
            Y = max(0, min(255, int(Y)))
            U = int(40 * math.sin(gx / 700 + y / 500)) & 255
            V = int(40 * math.cos(gx / 450 - y / 800)) & 255
            i = (y * width + x) * 2
            out[i:i + 4] = bytes((U, Y, V, max(0, Y - 2)))
    return bytes(out)


def count(rows, width, code, frame):
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM); u.mem_map(0, 0x4000000)
    u.mem_write(0x8000, (d / 'sort-arm.bin').read_bytes())
    u.mem_write(FRAME, frame)
    u.reg_write(UC_ARM_REG_SP, 0xFF0000); u.reg_write(UC_ARM_REG_LR, 0xF00000)
    for r, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), (rows, width, FRAME, code)):
        u.reg_write(r, v)
    md = Cs(CS_ARCH_ARM, CS_MODE_ARM); cache = {}; n = [0]
    def blk(m, a, s, c):
        if (a, s) not in cache: cache[(a, s)] = sum(1 for _ in md.disasm(bytes(m.mem_read(a, s)), a))
        n[0] += cache[(a, s)]
    u.hook_add(UC_HOOK_BLOCK, blk); u.emu_start(sym['strip'], 0xF00000)
    return n[0]


# direction key range amount length, as film_sort.h numbers them
CASES = [(0x00012, 'Rows, brightness, highlights, Mid, Long (the defaults, across)'),
         (0x20012, 'Columns, brightness, highlights, Mid, Long (the defaults)'),
         (0x00333, 'Rows, brightness, edges, Max, Full'),
         (0x20333, 'Columns, brightness, edges, Max, Full'),
         (0x21330, 'Columns, hue, edges, Max, Short'),
         (0x02232, 'Rows, saturation, midtones, High, Long')]
rows_a, rows_b = pattern(W, 16), pattern(W, 48)
cols_a, cols_b = pattern(64, H), pattern(192, H)
for code, name in CASES:
    if code >> 16 >= 2:
        a, b = count(H, 64, code, cols_a), count(H, 192, code, cols_b)
        per = (b - a) / 128
        total = a - 64 * per + W * per
    else:
        a, b = count(16, W, code, rows_a), count(48, W, code, rows_b)
        per = (b - a) / 32
        total = a - 16 * per + H * per
    print(f'{name}: {total / (W * H):.1f} instr/pixel; L frame {total / 1e6:.0f} M instr '
          f'(~{total * 1.5 / 144e6:.1f} s at 144 MHz, CPI 1.5, before memory stalls)', flush=True)
