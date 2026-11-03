#!/usr/bin/env python3
"""The V9968 System Controller's Config ROM (8MB SPI flash) must survive a
restart of openMSX (it is saved in openMSX's persistent data directory:
~/.openMSX/persistent on Linux, Documents\\openMSX\\persistent on Windows).

Run 1 erases a 64kB block, writes a random byte and exits; run 2 (a new
openMSX process) reads it back. Runs with 'renderer none' (no GPU needed).
Usage: flash_persist.py [--openmsx PATH] [--machine NAME]
"""
import argparse
import os
import random
import subprocess
import sys
import tempfile

from xos_state import find_openmsx

ADDR = 0x7F1234  # in the last 64kB block, away from what the tests use

COMMON = r'''
set throttle off
proc out {p v} { debug write ioports $p [expr {$v & 0xFF}] }
proc in {p} { debug read ioports $p }
proc cmd {c} { out 0x46 $c }
proc addr {a} { out 0x43 $a; out 0x44 [expr {$a >> 8}]; out 0x45 [expr {$a >> 16}] }
proc enable {} { out 0x40 0x80; out 0x41 0x01; out 0x42 0x01 }
# The controller ignores writes while it executes a command (#40 reads FFh),
# so every step first waits for #40 = 7Fh.
proc when_idle {body {n 0}} {
	if {$n > 500} { puts stderr "FLASH TIMEOUT"; exit }
	if {[in 0x40] != 0x7F} { after time 0.001 [list when_idle $body [incr n]]; return }
	uplevel #0 $body
}
# wait until the flash itself is not busy (status BUSY = 0), then run $body
proc when_ready {body {n 0}} {
	if {$n > 200} { puts stderr "FLASH TIMEOUT"; exit }
	when_idle [list status_then $body $n]
}
proc status_then {body n} {
	cmd 4
	when_idle [list check_busy $body $n]
}
proc check_busy {body n} {
	if {[in 0x47] & 1} { after time 0.02 [list when_ready $body [incr n]]; return }
	uplevel #0 $body
}
'''

WRITE = COMMON + r'''
after time 3 {
	enable
	addr %(addr)d; cmd 2
	when_ready {
		addr %(addr)d; out 0x47 %(value)d; cmd 1
		when_ready {
			addr %(addr)d; cmd 0
			when_idle { puts stderr "WROTE [in 0x47]"; exit }
		}
	}
}
'''

READ = COMMON + r'''
after time 3 {
	enable
	when_ready {
		addr %(addr)d; cmd 0
		when_idle { puts stderr "READ [in 0x47]"; exit }
	}
}
'''


def run(openmsx, machine, script):
    with tempfile.NamedTemporaryFile('w', suffix='.tcl', delete=False) as f:
        f.write(script)
        path = f.name
    try:
        p = subprocess.run([openmsx, '-command', 'set renderer none', '-machine', machine,
                            '-script', path], capture_output=True, text=True, timeout=180)
    finally:
        os.remove(path)
    return p.stdout + p.stderr


def value_of(log, tag):
    for line in log.splitlines():
        if line.startswith(tag + ' '):
            return int(line.split()[1])
    print(log[-2000:])
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--openmsx', default=find_openmsx())
    ap.add_argument('--machine', default='C-BIOS_MSX2++_V9968')
    a = ap.parse_args()
    value = random.randint(1, 0xFE)
    p = {'addr': ADDR, 'value': value}
    wrote = value_of(run(a.openmsx, a.machine, WRITE % p), 'WROTE')
    read = value_of(run(a.openmsx, a.machine, READ % p), 'READ')
    ok = (wrote == value and read == value)
    print('%s flash byte survives a restart (wrote %s, read back %s, expected %d)'
          % ('PASS' if ok else 'FAIL', wrote, read, value))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
