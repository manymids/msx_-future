#!/usr/bin/env python3
"""Short MCP smoke test of openMSX's ARCL server, for any OS.

Meant for CI machines without a GPU (Windows runners): openMSX runs with
'renderer none', so arcl_screenshot may answer with an error instead of an
image; everything else is checked: the MCP handshake, layers, frame
stepping, L2 reads, the path rules, and that openMSX exits when the client
closes stdin.

Usage: smoke_mcp.py --openmsx PATH [--machine NAME]
"""
import argparse
import os
import sys
import tempfile
import time

from mcp_client import Client

fails = 0


def check(name, ok, detail=''):
    global fails
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else ': ' + str(detail)), flush=True)
    if not ok:
        fails += 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--openmsx', required=True)
    ap.add_argument('--machine', default='C-BIOS_MSX2+')
    a = ap.parse_args()
    err = os.path.join(tempfile.gettempdir(), 'arcl_smoke_stderr.txt')
    c = Client(['-command', 'set renderer none', '-machine', a.machine, '-mcp-layers', 'all'],
               a.openmsx, err)
    names = [t['name'] for t in c.call('tools/list')['tools']]
    check('tools/list has Control, L0, L1 and L2 tools',
          all(n in names for n in ['arcl_run', 'arcl_screenshot', 'arcl_console_read', 'arcl_registers']),
          names)
    s, e, _ = c.tool('arcl_status')
    check('status: machine msx, paused at frame 0, ARCL spec 0.6',
          s.get('machine') == 'msx' and s.get('state') == 'paused' and s.get('frame') == 0 and
          s.get('arcl_spec') == '0.6', s)
    print('  openMSX messages go to: %s' % s.get('openmsx_log'))
    s, e, _ = c.tool('arcl_run', {'frames': 120})
    check('arcl_run 120 frames', s.get('frames_used') == 120 and s.get('frame') == 120, s)
    s, e, _ = c.tool('arcl_registers')
    check('arcl_registers', not e and s['registers']['pc'].startswith('0x') and len(s['registers']['pc']) == 6, s)
    s, e, _ = c.tool('arcl_read_mem', {'address': 0, 'length': 16})
    check('arcl_read_mem (BIOS ROM)', not e and len(s['data']) == 32 and s['address'] == '0x0000', s)
    s, e, imgs = c.tool('arcl_screenshot', {'w': 32, 'h': 16, 'scale': 2})
    check('arcl_screenshot: image or a clean error',
          (not e and len(imgs) == 1) or (e and isinstance(s.get('error'), dict) and 'code' in s['error']), s)
    for bad in ['C:/x.png', 'a\\b.png', 'CON.png', 'lpt1', '../x.png', '/x.png', 'a/b. ']:
        s, e, _ = c.tool('arcl_screenshot', {'path': bad})
        err = s.get('error') or {}
        check('path refused: %r' % bad, e and err.get('code') == 'path_denied' and 'path' in err.get('message', ''), s)
    s, e, _ = c.tool('arcl_run', {'frames': 30})
    check('still responsive after errors', s.get('frames_used') == 30, s)

    # closing stdin ends openMSX
    c.p.stdin.close()
    t0 = time.time()
    while c.p.poll() is None and time.time() - t0 < 30:
        time.sleep(0.2)
    check('openMSX exits when the client closes stdin', c.p.poll() is not None,
          'still running after 30 s')
    if c.p.poll() is None:
        c.p.kill()
    if c.xvfb:
        c.xvfb.terminate()
    print('FAILS %d' % fails, flush=True)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
