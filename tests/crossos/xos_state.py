#!/usr/bin/env python3
"""Cross-OS savestate check: a savestate made on one OS must load on another
and continue identically.

  xos_state.py save DIR   build a V9968 / Geo3D state, write DIR/state.oms and
                          DIR/fingerprint.txt
  xos_state.py load DIR   load DIR/state.oms and compare with
                          DIR/fingerprint.txt (exit status 1 on a mismatch)

The fingerprint covers the frame number, emulated time, CPU registers, VDP
registers and status, the CPU's memory view and all 256kB of VRAM (per-kB
checksums), at the save point and 100 frames later (so it also checks that
emulation continues the same way, including a VDP command that was running
when the state was saved).

Options: --openmsx PATH, --machine NAME (default C-BIOS_MSX2++_V9968).
Runs with 'renderer none', so no GPU is needed.
"""
import argparse
import difflib
import glob
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def find_openmsx():
    d = os.path.join(HERE, '..', '..', 'openMSX', 'derived', '*')
    if os.name == 'nt':
        pats = ['install/openmsx-mcp.exe', 'install/openmsx.exe', 'bindist/install/openmsx.exe']
    else:
        pats = ['bin/openmsx']
    cands = [c for p in pats for c in glob.glob(os.path.join(d, p))]
    return os.path.abspath(max(cands, key=os.path.getmtime)) if cands else 'openmsx'


def run(openmsx, machine, mode, state, out):
    env = dict(os.environ, XOS_MODE=mode, XOS_STATE=state, XOS_OUT=out)
    cmd = [openmsx, '-command', 'set renderer none', '-machine', machine,
           '-script', os.path.join(HERE, 'xos_state.tcl')]
    p = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=300)
    log = p.stdout + p.stderr
    if 'XOS DONE' not in log:
        print(log[-3000:])
        sys.exit('openMSX did not finish (%s)' % mode)
    for line in log.splitlines():
        if 'XOS WARNING' in line:
            print(line)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mode', choices=['save', 'load'])
    ap.add_argument('dir')
    ap.add_argument('--openmsx', default=find_openmsx())
    ap.add_argument('--machine', default='C-BIOS_MSX2++_V9968')
    a = ap.parse_args()
    os.makedirs(a.dir, exist_ok=True)
    state = os.path.abspath(os.path.join(a.dir, 'state.oms'))
    expect = os.path.join(a.dir, 'fingerprint.txt')
    if a.mode == 'save':
        run(a.openmsx, a.machine, 'save', state, expect)
        print('saved %s (%d bytes) and %s' % (state, os.path.getsize(state), expect))
        return 0
    got = os.path.join(a.dir, 'fingerprint-loaded.txt')
    run(a.openmsx, a.machine, 'load', state, got)
    e = open(expect).read().splitlines()
    g = open(got).read().splitlines()
    if e == g:
        print('PASS loaded state continues identically (%d fingerprint lines)' % len(e))
        return 0
    print('FAIL fingerprints differ:')
    for line in list(difflib.unified_diff(e, g, 'saved', 'loaded', lineterm=''))[:40]:
        print('  ' + line[:200])
    return 1


if __name__ == '__main__':
    sys.exit(main())
