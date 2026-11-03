#!/usr/bin/env python3
"""Tests of the ARCL MCP server of openMSX (arcl_common_spec.md v0.5, P0-P1).

Covers the acceptance list of the spec (9.) plus layers, inputs, macro and
console. Needs the C-BIOS_MSX2+ machine (installed with openMSX), z80asm for
the test cartridge (shell.asm, prebuilt as shell.rom) and Xvfb when there is
no display. Usage: test_arcl.py [--openmsx PATH] [--no-gpu]
"""
import argparse
import io
import os
import struct
import sys
import tempfile
import zlib

from mcp_client import Client

HERE = os.path.dirname(os.path.abspath(__file__))
ROM = os.path.join(HERE, 'shell.rom')
fails = 0
NO_GPU = False      # --no-gpu: openMSX runs with 'renderer none'
savestates = set()  # files to remove at the end (as openMSX reports them)


def check(name, ok, detail=''):
    global fails
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else ': ' + str(detail)))
    if not ok:
        fails += 1


def png_size(data):
    w, h = struct.unpack('>II', data[16:24])
    return w, h


def png_pixels(data):
    """RGB(A) rows of a non-interlaced 8 bit PNG (enough for openMSX output)."""
    pos = 8
    w = h = 0
    ctype = 0
    idat = b''
    while pos < len(data):
        n = struct.unpack('>I', data[pos:pos + 4])[0]
        t = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + n]
        if t == b'IHDR':
            w, h, _, ctype = struct.unpack('>IIBB', body[:10])
        elif t == b'IDAT':
            idat += body
        pos += 12 + n
    bpp = 4 if ctype == 6 else 3
    raw = zlib.decompress(idat)
    rows = []
    prev = bytearray(w * bpp)
    i = 0
    for _ in range(h):
        f = raw[i]
        line = bytearray(raw[i + 1:i + 1 + w * bpp])
        i += 1 + w * bpp
        for x in range(len(line)):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, bpp, rows


def screenshot_checks(c):
    s, e, imgs = c.tool('arcl_screenshot', {'x': 32, 'y': 24, 'w': 64, 'h': 16, 'scale': 4, 'grid': 8})
    check('screenshot crop+scale size', not e and png_size(imgs[0]) == (256, 64) and
          s['size'] == {'w': 256, 'h': 64}, s)
    check('screenshot reports frame size and crop',
          s['frame_size']['w'] in (320, 640) and s['crop'] == {'x': 32, 'y': 24, 'w': 64, 'h': 16}, s)
    w, h, bpp, rows = png_pixels(imgs[0])
    check('grid lines drawn (magenta)', rows[0][0:3] == b'\xff\x00\xff', rows[0][0:6])
    s, e, imgs = c.tool('arcl_screenshot', {'scale': 16})
    check('too large screenshot refused with advice', e and 'crop' in s['error'], s)
    s, e, imgs = c.tool('arcl_screenshot', {'path': 'arcl_test_shot.png', 'inline': False})
    check('screenshot saved under the root, not inline', not e and not imgs and
          os.path.exists(s['path']), s)
    if not e:
        os.remove(s['path'])



def skip(name):
    print('SKIP %s (renderer none)' % name)


def client(args, openmsx, err):
    pre = ['-command', 'set renderer none'] if NO_GPU else []
    return Client(pre + args, openmsx, err)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--openmsx')
    ap.add_argument('--no-gpu', action='store_true',
                    help="run openMSX with 'renderer none' (no OpenGL, e.g. CI): screenshot checks are skipped")
    a = ap.parse_args()
    global NO_GPU
    NO_GPU = a.no_gpu
    err = os.path.join(tempfile.gettempdir(), 'arcl_test_stderr.txt')

    # --- default layers: Control + L0 only
    c = client(['-machine', 'C-BIOS_MSX2+'], a.openmsx, err)
    names = [t['name'] for t in c.call('tools/list')['tools']]
    check('default layers: Control + L0 tools listed', 'arcl_run' in names and 'arcl_screenshot' in names)
    check('default layers: L1 tools not listed', 'arcl_console_read' not in names)
    check('default layers: L2 tools not listed', 'arcl_registers' not in names)
    s, e, _ = c.tool('arcl_run', {'frames': 5, 'until_break': True})
    check('until_break refused without L2', e, s)
    s, e, _ = c.tool('arcl_console_read')
    check('L1 tool refused when L1 is disabled', e and 'not enabled' in s['error'], s)
    s, e, _ = c.tool('arcl_run', {'frames': 5, 'text_match': 'x'})
    check('text_match refused without L1', e, s)
    s, e, _ = c.tool('arcl_status')
    check('status: machine is msx', s['machine'] == 'msx', s)
    check('starts stopped at frame 0', s['state'] == 'stopped' and s['frame'] == 0, s)
    c.close()

    # --- L0 + L1 with the test shell cartridge
    c = client(['-machine', 'C-BIOS_MSX2+', '-mcp-layers', 'L0,L1', '-cart', ROM], a.openmsx, err)
    # acceptance 2: only arcl_run to reach the prompt (no real-time waits)
    s, e, _ = c.tool('arcl_run', {'frames': 1200, 'text_match': 'Ok'})
    check('arcl_run text_match reaches the prompt', s['stop_reason'] == 'text_match', s)
    check('frames_used equals the frame advance', s['frames_used'] == s['frame'], s)
    s, e, _ = c.tool('arcl_run', {'frames': 300})  # C-BIOS drops keys typed right after boot
    check('arcl_run stops after exactly N frames', s['frames_used'] == 300 and s['stop_reason'] == 'frames', s)
    f0 = s['frame']
    s, e, _ = c.tool('arcl_status')
    check('frame unchanged while stopped (Observation)', s['frame'] == f0, s)

    # acceptance 6: crop + scale
    if NO_GPU:
        s, e, imgs = c.tool('arcl_screenshot', {'w': 64, 'h': 16})
        check('no renderer: arcl_screenshot answers with a clean error', e and 'error' in s, s)
        for n in ['screenshot crop+scale size', 'screenshot reports frame size and crop',
                  'grid lines drawn', 'too large screenshot refused', 'screenshot saved under the root']:
            skip(n)
    else:
        screenshot_checks(c)
    s, e, _ = c.tool('arcl_screenshot', {'path': '../x.png'})
    check('path traversal refused', e and 'path' in s.get('error', ''), s)

    # L1
    s, e, _ = c.tool('arcl_console_read')
    # L1
    s, e, _ = c.tool('arcl_console_read')
    check('console_read SCREEN 0 lines', s['lines'][:2] == ['ARCL TEST SHELL', 'Ok'] and s['cursor']['row'] == 2, s)
    s, e, _ = c.tool('arcl_command', {'command': 'HELLO'})
    check('arcl_command output', s.get('output') == ['ECHO: HELLO'] and s['stop_reason'] == 'prompt', s)
    s, e, _ = c.tool('arcl_command', {'command': 'WAIT'})
    check('arcl_command waits for a slow command', s.get('output') == ['ECHO: WAIT'] and s['frames_used'] > 60, s)
    for i in range(12):  # scroll the screen
        s, e, _ = c.tool('arcl_command', {'command': 'LINE%d' % i})
    check('arcl_command output after scrolling', s.get('output') == ['ECHO: LINE11'], s)

    # acceptance 7: input state
    c.tool('arcl_key', {'key': 'SHIFT', 'action': 'press'})
    c.tool('arcl_run', {'frames': 2})
    s, e, _ = c.tool('arcl_input_state')
    check('pressed key visible in input_state', 'SHIFT' in s['arcl_keys'] and 'SHIFT' in s['matrix_keys_down'], s)
    c.tool('arcl_key', {'key': 'SHIFT', 'action': 'release'})
    s, e, _ = c.tool('arcl_input_state')
    check('released key gone', 'SHIFT' not in s['arcl_keys'] and 'SHIFT' not in s['matrix_keys_down'], s)
    s, e, _ = c.tool('arcl_key', {'key': 'NOSUCHKEY'})
    check('unknown key refused', e, s)
    s, e, _ = c.tool('arcl_joypad', {'port': 1, 'buttons': ['up', 'a'], 'action': 'press'})
    check('joypad press', not e and sorted(s['held']) == ['a', 'up'], s)
    s, e, _ = c.tool('arcl_input_state')
    check('joypad held in input_state', sorted(s['ports']['joyporta']['held']) == ['a', 'up'], s)
    s, e, _ = c.tool('arcl_clear_input')
    s, e, _ = c.tool('arcl_input_state')
    check('clear_input releases joypad', s['ports']['joyporta']['held'] == [], s)
    s, e, _ = c.tool('arcl_mouse', {'port': 'B', 'dx': 10, 'button': 'left', 'action': 'tap', 'frames': 3})
    check('mouse tap (plugged automatically)', not e and s['frames_used'] == 3 and s['port'] == 'joyportb', s)
    s, e, _ = c.tool('arcl_input_state')
    check('mouse in port B, button released after tap',
          s['ports']['joyportb']['device'] == 'mouse' and s['ports']['joyportb']['held'] == [], s)

    # macro: input + run + observation in one call; failure stops and reports
    s, e, imgs = c.tool('arcl_input_macro', {'steps': [
        {'tool': 'arcl_type', 'args': {'text': 'MACRO\n'}},
        {'tool': 'arcl_run', 'args': {'frames': 30}},
        {'tool': 'arcl_console_read'},
    ] + ([] if NO_GPU else [{'tool': 'arcl_screenshot', 'args': {'w': 64, 'h': 32}}])})
    lines = s['steps'][2]['lines'] if not e else []
    check('macro runs all steps', not e and s['applied'] == (3 if NO_GPU else 4) and 'ECHO: MACRO' in lines, s)
    if NO_GPU:
        skip('macro returns the screenshot image')
    else:
        check('macro returns the screenshot image', len(imgs) == 1 and png_size(imgs[0]) == (64, 32))
    s, e, _ = c.tool('arcl_input_macro', {'steps': [
        {'tool': 'arcl_run', 'args': {'frames': 1}},
        {'tool': 'arcl_key', 'args': {'key': 'BAD'}},
        {'tool': 'arcl_run', 'args': {'frames': 1}},
    ]})
    check('macro stops at the failing step', e and s['applied'] == 1 and s['failed_step'] == 1 and
          len(s['steps']) == 2, s)
    s, e, _ = c.tool('arcl_input_macro', {'steps': [{'tool': 'arcl_run', 'args': {'frames': 40000}}]})
    check('macro frame limit', e and 'max' in s['error'], s)
    s, e, _ = c.tool('arcl_input_macro', {'steps': [{'tool': 'arcl_reset'}]})
    check('macro refuses non-input tools', e, s)

    # acceptance 3: save -> act -> load -> same act gives the same picture
    def act():
        s1, _, _ = c.tool('arcl_input_macro', {'steps': [
            {'tool': 'arcl_type', 'args': {'text': 'SAME\n'}},
            {'tool': 'arcl_joypad', 'args': {'buttons': 'right', 'frames': 7}},
            {'tool': 'arcl_run', 'args': {'frames': 23}},
        ]})
        if NO_GPU:  # compare the text screen instead of the picture
            s2, _, _ = c.tool('arcl_console_read')
            return s1['frames_used'], s2['frame'], '\n'.join(s2['lines'])
        s2, _, im = c.tool('arcl_screenshot')
        return s1['frames_used'], s2['frame'], png_pixels(im[0])[3]
    s, e, _ = c.tool('arcl_save_state', {'name': 'arcltest'})
    savestates.add(s.get('file', ''))
    fsave = s['frame']
    check('save_state', not e, s)
    u1, fr1, img1 = act()
    s, e, _ = c.tool('arcl_load_state', {'name': 'arcltest'})
    check('load_state restores the frame number', not e and s['frame'] == fsave, s)
    u2, fr2, img2 = act()
    check('same inputs after load: same frames', (u1, fr1) == (u2, fr2), (u1, fr1, u2, fr2))
    check('same inputs after load: identical %s' % ('text screen' if NO_GPU else 'picture'),
          img1 == img2)

    # acceptance 4: screenshots while running continuously
    s, e, _ = c.tool('arcl_resume')
    check('resume: running', s['state'] == 'running', s)
    if NO_GPU:
        skip('screenshots while running')
    else:
        ok = True
        for _ in range(5):
            s, e, imgs = c.tool('arcl_screenshot')
            ok = ok and not e and png_size(imgs[0]) == (s['frame_size']['w'], s['frame_size']['h'])
        check('screenshots while running', ok)
    s, e, _ = c.tool('arcl_pause')
    check('pause: stopped', s['state'] == 'stopped', s)
    s, e, _ = c.tool('arcl_reset')
    check('reset: frame restarts', s['frame'] < 5, s)
    c.close()

    # --- L2 (debug): labels of shell.asm
    DONE, ANSWER, CALL_PUTS = 0x4036, 0x4054, 0x4057
    c = client(['-machine', 'C-BIOS_MSX2+', '-mcp-layers', 'all', '-cart', ROM], a.openmsx, err)
    names = [t['name'] for t in c.call('tools/list')['tools']]
    check('L2 tools listed with -mcp-layers all',
          all(n in names for n in ['arcl_registers', 'arcl_write_registers', 'arcl_read_mem',
                                   'arcl_write_mem', 'arcl_disasm', 'arcl_stack',
                                   'arcl_breakpoint', 'arcl_step']))
    c.tool('arcl_run', {'frames': 500})
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': '0x4036'})
    bp_exec = s['breakpoint']['id']
    check('add exec breakpoint', not e and s['breakpoint']['type'] == 'exec', s)
    s, e, _ = c.tool('arcl_type', {'text': 'AB\n'})
    check('a hit stops arcl_type too (L2)', s['stop_reason'] == 'breakpoint' and
          s['break']['pc'] == '4036' and s['break']['kind'] == 'exec', s)
    s, e, _ = c.tool('arcl_registers')
    check('registers at the breakpoint', s['registers']['pc'] == '4036' and s['instruction'].startswith('xor'), s)
    check('not halted at the breakpoint', s['halted'] is False, s)
    s, e, _ = c.tool('arcl_step')
    check('step one instruction', s['registers']['pc'] == '4037' and s['steps'] == 1, s)
    s, e, _ = c.tool('arcl_disasm', {'count': 3})
    check('disasm from PC', s['lines'][0]['address'] == '4037' and s['lines'][0].get('pc') and
          s['lines'][0]['text'].startswith('ld') and s['lines'][0]['bytes'] == '12', s)
    s, e, _ = c.tool('arcl_read_mem', {'address': 'C000h', 'length': 2})
    check('read_mem sees the typed line', s['hex'] == '4142', s)
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'remove', 'id': bp_exec})
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': ANSWER})
    s, e, _ = c.tool('arcl_run', {'frames': 60})
    check('run to the next breakpoint', s['stop_reason'] == 'breakpoint' and s['break']['pc'] == '4054', s)
    s, e, _ = c.tool('arcl_step')
    check('step to the call', s['registers']['pc'] == '%04X' % CALL_PUTS and s['instruction'].startswith('call'), s)
    s, e, _ = c.tool('arcl_step', {'over': True})
    check('step over the call', s['registers']['pc'] == '%04X' % (CALL_PUTS + 3) and
          s['stop_reason'] == 'stepped_over', s)
    s, e, _ = c.tool('arcl_stack', {'count': 2})
    check('stack', len(s['words']) == 2 and s['sp'] == s['words'][0]['address'], s)
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'clear'})
    check('clear breakpoints', s['breakpoints'] == [], s)
    c.tool('arcl_run', {'frames': 30})  # back to the prompt (C-BIOS drops keys typed while printing)

    # watchpoints: memory write, with the writer and the value
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'type': 'write', 'address': '0xC000', 'length': 4})
    s, e, _ = c.tool('arcl_input_macro', {'steps': [
        {'tool': 'arcl_type', 'args': {'text': 'Z'}}, {'tool': 'arcl_run', 'args': {'frames': 30}}]})
    check('a hit ends the macro', s.get('stop_reason') == 'breakpoint' and s['applied'] == len(s['steps']), s)
    b = s.get('break', {})
    check('write watchpoint: value, address and writer', s['stop_reason'] == 'breakpoint' and
          b.get('value') == '5A' and b.get('address') == 'C000' and b.get('pc') == '4032' and
          b.get('instruction', '').startswith('ld') and 'write of 5A' in b.get('description', ''), s)
    s, e, _ = c.tool('arcl_run', {'frames': 30, 'until_break': False})
    check('until_break false ignores hits', s['stop_reason'] == 'frames', s)
    c.tool('arcl_breakpoint', {'action': 'clear'})
    # I/O watchpoint: the BIOS reads the keyboard row (port A9h) every interrupt
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'type': 'read', 'space': 'io', 'address': '0xA9'})
    s, e, _ = c.tool('arcl_run', {'frames': 10})
    b = s.get('break', {})
    check('I/O read watchpoint', s['stop_reason'] == 'breakpoint' and b.get('space') == 'io' and
          b.get('address') == 'A9' and 'read of' in b.get('description', ''), s)
    check('a hit stops within the frame', s['frames_used'] <= 1, s)
    c.tool('arcl_breakpoint', {'action': 'clear'})

    # memory / registers write
    s, e, _ = c.tool('arcl_write_mem', {'address': 0xC100, 'data': '11 22 33'})
    s, e, _ = c.tool('arcl_read_mem', {'address': 0xC100, 'length': 3})
    check('write_mem / read_mem', s['hex'] == '112233', s)
    s, e, _ = c.tool('arcl_write_mem', {'address': 0, 'data': [1], 'space': 'VRAM'})
    s, e, _ = c.tool('arcl_read_mem', {'address': 0, 'length': 1, 'space': 'VRAM'})
    check('other spaces (VRAM)', s['hex'] == '01', s)
    s, e, _ = c.tool('arcl_read_mem', {'address': 0, 'space': 'nosuch'})
    check('unknown space refused', e, s)
    s, e, _ = c.tool('arcl_write_registers', {'registers': {'bc': '0x1234', 'a': 0x56}})
    check('write_registers', s['registers']['bc'] == '1234' and s['registers']['af'].startswith('56'), s)
    s, e, _ = c.tool('arcl_write_registers', {'registers': {'a': 0x56, 'xyz': 1}})
    check('unknown register refused, nothing written', e, s)

    # breakpoints survive a state load
    s, e, _ = c.tool('arcl_save_state', {'name': 'arcltest'})
    savestates.add(s.get('file', ''))
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': DONE})
    c.tool('arcl_load_state', {'name': 'arcltest'})
    s, e, _ = c.tool('arcl_type', {'text': 'Q\n'})
    check('breakpoint still active after load_state', s['stop_reason'] == 'breakpoint' and
          s['break']['pc'] == '4036', s)
    s, e, _ = c.tool('arcl_status')
    check('status has the last break', s['last_break']['pc'] == '4036', s)
    c.close()

    for f in savestates:  # (~/.openMSX/... or Documents\openMSX\... on Windows)
        for g in (f, os.path.splitext(f)[0] + '.png'):  # + the thumbnail
            if f and os.path.exists(g):
                os.remove(g)
    print('FAILS %d' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
