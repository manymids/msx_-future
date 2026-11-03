#!/usr/bin/env python3
"""Emulation speed without throttling (informational, to compare OSes):
how many seconds of MSX time openMSX emulates per real second, with
'renderer none', on the V9968 machine
  - idle (C-BIOS waiting), and
  - with the V9968 command engine busy (back-to-back LMMV over 256x212).
Usage: speed.py [--openmsx PATH] [--machine NAME]
"""
import argparse
import os
import subprocess
import sys
import tempfile

from xos_state import find_openmsx

SCRIPT = r'''
set throttle off
proc out {p v} { debug write ioports $p [expr {$v & 0xFF}] }
proc vreg {r v} { out 0x99 $v; out 0x99 [expr {0x80 | $r}] }
proc measure {label secs next} {
	set t0 [clock microseconds]
	set e0 [machine_info time]
	after time $secs [list report $label $t0 $e0 $next]
}
proc report {label t0 e0 next} {
	set real [expr {([clock microseconds] - $t0) / 1e6}]
	set emu [expr {[machine_info time] - $e0}]
	puts stderr [format "SPEED %%s %%.1f" $label [expr {$emu / $real}]]
	uplevel #0 $next
}
proc lmmv_loop {} {
	if {!([debug read {VDP status regs} 2] & 1)} {
		foreach {r v} {36 0 37 0 38 0 39 0 40 0 41 1 42 212 43 0 44 0x5A 45 0} { vreg $r $v }
		vreg 46 0x80
	}
	after time 0.001 lmmv_loop
}
after time 3 {
	measure idle 20 {
		vreg 0 0x06; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80
		lmmv_loop
		measure vdp_commands 20 exit
	}
}
'''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--openmsx', default=find_openmsx())
    ap.add_argument('--machine', default='C-BIOS_MSX2++_V9968')
    a = ap.parse_args()
    with tempfile.NamedTemporaryFile('w', suffix='.tcl', delete=False) as f:
        f.write(SCRIPT.replace('%%', '%'))
        path = f.name
    try:
        p = subprocess.run([a.openmsx, '-command', 'set renderer none', '-machine', a.machine,
                            '-script', path], capture_output=True, text=True, timeout=600)
    finally:
        os.remove(path)
    lines = [l for l in (p.stdout + p.stderr).splitlines() if l.startswith('SPEED ')]
    if len(lines) != 2:
        print((p.stdout + p.stderr)[-2000:])
        return 1
    for l in lines:
        _, label, x = l.split()
        print('emulation speed (%s): %sx real time' % (label, x))
    return 0


if __name__ == '__main__':
    sys.exit(main())
