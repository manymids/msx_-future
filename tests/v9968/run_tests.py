#!/usr/bin/env python3
"""Regression tests for the V9968 emulation in openMSX.

Each t_*.tcl script drives the VDP directly through the 'ioports'
debuggable while the Z80 runs an idle cartridge (DI; JR $), and prints
PASS/FAIL lines followed by "FAILS <n>". Some tests also save screenshots
that are checked here (needs Pillow).

Usage:
    run_tests.py [--openmsx PATH] [--samples DIR] [--keep DIR] [--no-gpu]

--openmsx  openMSX binary (default: the most recently built
           ../../openMSX/derived/*/bin/openmsx)
--samples  directory with the V9968 sample ROMs (V9968_samples.zip from
           https://github.com/hra1129/V9968_Cartridge/tree/main/doc/manual);
           when given, each sample is started and a screenshot is saved.
--keep     directory to keep the screenshots in (default: a temp dir)
--no-gpu   run openMSX with 'renderer none' (machines without OpenGL, such as
           CI runners): everything but the screenshot checks is tested

t_vram4m.tcl checks the 4MB VRAM banks (R#28-R#30).

Tests run on the machine 'C-BIOS_MSX2++_V9968' unless their first line is
'# openmsx-args: ...' (t_vdp2.tcl: C-BIOS_MSX2+ with the HRA_V9968 and
geo3d88 extensions). These machines and extensions are installed together
with openMSX. Without a display, the tests are run under xvfb-run when that
is available.
"""

import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MACHINE = 'C-BIOS_MSX2++_V9968'


def find_openmsx():
    """The most recently built openMSX: derived/*/bin/openmsx (Linux),
    derived/*/install/openmsx-mcp.exe or openmsx.exe (Windows MSVC; the
    console exe first, its stdout/stderr are always connected),
    derived/*/bindist/install/openmsx.exe (MinGW)."""
    d = os.path.join(HERE, '..', '..', 'openMSX', 'derived', '*')
    if os.name == 'nt':
        pats = ['install/openmsx-mcp.exe', 'install/openmsx.exe', 'bindist/install/openmsx.exe']
    else:
        pats = ['bin/openmsx']
    cands = [c for p in pats for c in glob.glob(os.path.join(d, p))]
    return os.path.abspath(max(cands, key=os.path.getmtime)) if cands else 'openmsx'


def tcl_path(path):
    """A file name inside Tcl source: '/' separators (a '\\' is an escape)."""
    return path.replace('\\', '/')


def make_idle_rom(path):
    rom = bytearray(16384)
    rom[0:4] = b'AB\x10\x40'                 # cartridge header, INIT = 0x4010
    rom[0x10:0x13] = bytes([0xF3, 0x18, 0xFE])  # DI; JR $
    with open(path, 'wb') as f:
        f.write(rom)


def test_args(script):
    """openMSX arguments of a test: '# openmsx-args: ...' on its first
    line, otherwise the V9968 machine."""
    with open(script) as f:
        first = f.readline()
    if first.startswith('# openmsx-args:'):
        return first.split(':', 1)[1].split()
    return ['-machine', MACHINE]


NO_GPU = False  # --no-gpu: 'renderer none', screenshots skipped


def run_openmsx(openmsx, args, shotdir, timeout=300, machine_args=None):
    env = dict(os.environ, SHOTDIR=shotdir)
    pre = ['-command', 'set renderer none'] if NO_GPU else []
    cmd = [openmsx] + pre + (machine_args or ['-machine', MACHINE]) + args
    if not os.environ.get('DISPLAY') and shutil.which('xvfb-run'):
        cmd = ['xvfb-run', '-a', '-s', '-screen 0 1024x768x24'] + cmd
    p = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=timeout)
    return p.stdout + p.stderr


def check_images(shotdir):
    """Checks on the screenshots made by t_sprite.tcl and t_basic.tcl."""
    try:
        from PIL import Image
    except ImportError:
        print('SKIP image checks (Pillow not installed)')
        return 0
    fails = 0

    def img(name):
        return Image.open(os.path.join(shotdir, name + '.png')).convert('RGB')

    def check(name, ok):
        nonlocal fails
        print(('PASS ' if ok else 'FAIL ') + name)
        fails += 0 if ok else 1

    def sprite_rows(im):
        bg = im.getpixel((160, 200))
        return [y for y in range(im.size[1])
                if any(im.getpixel((x, y)) != bg for x in range(40, 280))]

    def count_blocks(im, y):
        # sprites are 8 dots wide with 8 dots space in between
        bg = im.getpixel((160, 200))
        n, inside = 0, False
        for x in range(32, 288):
            on = im.getpixel((x, y)) != bg
            if on and not inside:
                n += 1
            inside = on
        return n

    # S16: 12 sprites on one line, 8 visible without S16, 12 with S16
    off, on = img('spr_s16off'), img('spr_s16on')
    r_off, r_on = sprite_rows(off), sprite_rows(on)
    check('S16=0: 8 sprites visible on a line',
          bool(r_off) and count_blocks(off, r_off[0]) == 8)
    check('S16=1: 12 sprites visible on a line',
          bool(r_on) and count_blocks(on, r_on[0]) == 12)
    # SVNS: with R#23=20 the sprites move up 20 lines, unless SVNS=1
    r_scroll, r_svns = sprite_rows(img('spr_scroll')), sprite_rows(img('spr_svns'))
    check('R#23 scrolls sprites', bool(r_scroll) and r_on[0] - r_scroll[0] == 20)
    check('SVNS: sprites not affected by R#23', bool(r_svns) and r_svns[0] == r_on[0])
    # EPAL palette set: plane 0 uses palette entry 0x31 = pure red
    ep = img('spr_epal')
    r_ep = sprite_rows(ep)
    first = next((ep.getpixel((x, r_ep[0])) for x in range(32, 288)
                  if ep.getpixel((x, r_ep[0])) != ep.getpixel((160, 200))), None)
    check('EPAL palette set in sprite mode 2', first == (255, 0, 0))
    # SPS: plane 1 is displayed on top of plane 0 (rotated priority)
    tops = {img('spr_sps%d' % i).getpixel((32 + 102, 14 + 101 + 3)) for i in range(2, 6)}
    normal = img('spr_s16on').getpixel((32 + 2, r_on[0]))  # color of plane 0
    check('SPS changes the sprite priority', normal not in tops)
    # SCREEN8 (EPAL=0) + sprite mode 3: fixed color 9 (blue), the palette
    # set (3: entry 0x39 is red) is ignored
    r, g, bl = img('spr_sc8_sp3').getpixel((32 + 108, 14 + 108))[:3]
    check('SCREEN8 sprite mode 3: fixed 16 colors (color 9 = blue)',
          bl > 150 and r < 80 and g < 80)
    # 4MB VRAM: the background is displayed from bank 9 (R#29), which is
    # green (bank 0 is black)
    r, g, bl = img('vram_bg9').getpixel((160, 100))[:3]
    check('VRAM bank 9 displayed (R#29)', g > 200 and r < 60 and bl < 60)
    # EPAL in Graphic 7: border (R#7) and pixels are palette entry 0x80
    b = img('basic_epal')
    check('G7 EPAL border color', b.getpixel((5, 5)) == (255, 0, 131))
    check('G7 EPAL pixels, VRAM page 2 (A17)', b.getpixel((100, 16)) == (255, 0, 131))
    # second VDP (HRA_V9968 extension): its own video source
    v = img('vdp2_v9968')
    m = img('vdp2_msx')
    check('2nd VDP picture: backdrop is its palette 1 (red)', v.getpixel((5, 5)) == (255, 0, 0))
    check('2nd VDP picture: VRAM written through #88 (green)', v.getpixel((40, 14)) == (0, 255, 0))
    check('internal VDP picture is not the V9968 one', m.getpixel((5, 5)) != (255, 0, 0))
    return fails


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--openmsx', default=find_openmsx())
    ap.add_argument('--samples')
    ap.add_argument('--keep')
    ap.add_argument('--no-gpu', action='store_true',
                    help="run with 'renderer none' (no OpenGL, e.g. CI); screenshot checks are skipped")
    a = ap.parse_args()
    global NO_GPU
    NO_GPU = a.no_gpu
    print('openMSX: %s%s' % (a.openmsx, ' (renderer none)' if NO_GPU else ''))

    shotdir = a.keep or tempfile.mkdtemp(prefix='v9968test')
    os.makedirs(shotdir, exist_ok=True)
    idle = os.path.join(shotdir, 'idle.rom')
    make_idle_rom(idle)

    total = 0
    for t in sorted(glob.glob(os.path.join(HERE, 't_*.tcl'))):
        out = run_openmsx(a.openmsx, ['-cart', idle, '-script', t], shotdir,
                          machine_args=test_args(t))
        lines = [l for l in out.splitlines() if l.startswith(('PASS', 'FAIL', 'SKIP'))]
        print('== %s' % os.path.basename(t))
        for l in lines:
            print('  ' + l)
        fails = [l for l in lines if l.startswith('FAILS ')]
        n = int(fails[-1].split()[1]) if fails else 1
        if not fails:
            print('  FAIL: test did not finish')
            print(out[-2000:])
        total += n

    print('== screenshot checks')
    if NO_GPU:
        print('  SKIP (renderer none)')
    else:
        total += check_images(shotdir)

    if a.samples and NO_GPU:
        print('== samples: SKIP (they are checked with screenshots; renderer none)')
    elif a.samples:
        print('== samples (screenshots in %s)' % shotdir)
        for rom in sorted(glob.glob(os.path.join(a.samples, '*.rom'))):
            name = os.path.splitext(os.path.basename(rom))[0]
            tcl = os.path.join(shotdir, 'sample.tcl')
            with open(tcl, 'w') as f:
                f.write('set throttle off\nafter time 5 { set throttle on; '
                        'after time 1 { screenshot -raw -prefix x %s; exit } }\n'
                        % tcl_path(os.path.join(shotdir, 'sample_' + name + '.png')))
            run_openmsx(a.openmsx, ['-cart', rom, '-script', tcl], shotdir)
            ok = os.path.exists(os.path.join(shotdir, 'sample_' + name + '.png'))
            print('  %s %s' % ('PASS' if ok else 'FAIL', name))
            total += 0 if ok else 1

    print('TOTAL FAILURES: %d' % total)
    return 1 if total else 0


if __name__ == '__main__':
    sys.exit(main())
