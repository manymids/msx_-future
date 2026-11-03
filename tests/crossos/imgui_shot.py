#!/usr/bin/env python3
"""Visual check of the ImGui debugger's V9968 support (needs OpenGL, e.g.
Mesa llvmpipe on a CI machine): opens the VDP register window (V9968
section) and the palette editor (256-entry palette) on a V9968 machine set to
Graphic 7 + EPAL, and saves a screenshot of the whole window, ImGui included.
Uses a temporary OPENMSX_HOME, so the user's settings are not touched.

Usage: imgui_shot.py OUT.png [--openmsx PATH] [--machine NAME]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

from xos_state import find_openmsx

INI = """[Window][VDP registers]
Pos=4,30
Size=560,520
Collapsed=0

[Window][Palette editor]
Pos=570,30
Size=385,520
Collapsed=0

[openmsx][vdp registers]
show=1
explanation=1
openControl=1
openMode=0
openBase=0
openColor=0
openDisplay=0
openAccess=0
openV9958=0
openV9968=1
openCommand=0
openStatus=0

[openmsx][Palette editor]
show=1
palette=0
"""

SCRIPT = r'''
set throttle off
proc out {p v} { debug write ioports $p [expr {$v & 0xFF}] }
proc vreg {r v} { out 0x99 $v; out 0x99 [expr {0x80 | $r}] }
after time 3 {
	out 0x9C 0; vreg 21 0
	vreg 0 0x0E; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 20 0x18
	vreg 16 0
	for {set i 0} {$i < 256} {incr i} {
		out 0x9A [expr {$i & 31}]; out 0x9A [expr {($i >> 3) & 31}]; out 0x9A [expr {(255 - $i) & 31}]
	}
	set ::throttle on
	after realtime 4 {
		screenshot -with-osd -prefix x %(out)s
		puts stderr "SHOT DONE"
		exit
	}
}
'''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--openmsx', default=find_openmsx())
    ap.add_argument('--machine', default='C-BIOS_MSX2++_V9968')
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    home = tempfile.mkdtemp(prefix='openmsx-home-')
    try:
        os.makedirs(os.path.join(home, 'share'))
        # machines / extensions installed in the user's own data directory
        # (e.g. ~/.openMSX/share/machines on a development machine)
        user_share = os.path.join(os.path.expanduser('~'), '.openMSX' if os.name != 'nt' else 'openMSX', 'share')
        for sub in ('machines', 'extensions'):
            src = os.path.join(user_share, sub)
            if os.path.isdir(src):
                if os.name == 'nt':
                    shutil.copytree(src, os.path.join(home, 'share', sub))
                else:
                    os.symlink(src, os.path.join(home, 'share', sub))
        with open(os.path.join(home, 'share', 'imgui.ini'), 'w') as f:
            f.write(INI)
        script = os.path.join(home, 'shot.tcl')
        with open(script, 'w') as f:
            f.write(SCRIPT % {'out': out.replace('\\', '/')})
        env = dict(os.environ, OPENMSX_HOME=home)
        cmd = [a.openmsx, '-machine', a.machine, '-script', script,
               '-command', 'set scale_factor 3']
        if os.name != 'nt' and not env.get('DISPLAY') and shutil.which('xvfb-run'):
            cmd = ['xvfb-run', '-a', '-s', '-screen 0 1280x1024x24'] + cmd
        p = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=300)
        log = p.stdout + p.stderr
        ok = 'SHOT DONE' in log and os.path.exists(out)
        print('%s ImGui screenshot %s' % ('PASS' if ok else 'FAIL', out))
        if not ok:
            print(log[-3000:])
        return 0 if ok else 1
    finally:
        shutil.rmtree(home, ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
