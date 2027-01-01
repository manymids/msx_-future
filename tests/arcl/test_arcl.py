#!/usr/bin/env python3
"""Tests of the ARCL MCP server of openMSX (arcl_common_spec.md v0.6, unified profile).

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
import time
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


def code(s):
    """error.code of a tool failure (spec 12.1)."""
    err = s.get('error') if isinstance(s, dict) else None
    return err.get('code') if isinstance(err, dict) else None


def message(s):
    err = s.get('error') if isinstance(s, dict) else None
    return err.get('message', '') if isinstance(err, dict) else ''


def common_ok(s):
    """spec 12.2: machine, frame, state, running on every reply."""
    return (s.get('machine') == 'msx' and isinstance(s.get('frame'), int) and
            s.get('state') in ('paused', 'running') and s.get('running') == (s.get('state') == 'running'))


def rpc_code(c, name, args=None):
    """JSON-RPC error code of a tools/call (None if it was a result)."""
    msg = c.request('tools/call', {'name': name, 'arguments': args if args is not None else {}})
    return (msg.get('error') or {}).get('code')


def screenshot_checks(c):
    s, e, imgs = c.tool('arcl_screenshot', {'x': 32, 'y': 24, 'w': 64, 'h': 16, 'scale': 4, 'grid': 8})
    check('screenshot crop+scale size', not e and png_size(imgs[0]) == (256, 64) and
          (s['width'], s['height']) == (256, 64), s)
    check('screenshot reports source size and crop (spec 12.8)',
          s['source_width'] in (320, 640) and (s['x'], s['y'], s['w'], s['h'], s['scale']) == (32, 24, 64, 16, 4), s)
    w, h, bpp, rows = png_pixels(imgs[0])
    check('grid lines drawn (magenta)', rows[0][0:3] == b'\xff\x00\xff', rows[0][0:6])
    s, e, imgs = c.tool('arcl_screenshot', {'scale': 16})
    check('too large screenshot refused with advice', e and code(s) == 'limit_exceeded' and 'crop' in message(s), s)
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


def remove_state(path):
    """A state file and what goes with it (openMSX thumbnail, ARCL picture)."""
    if not path:
        return
    for g in (path, os.path.splitext(path)[0] + '.png', path + '.arclpic'):
        if os.path.exists(g):
            os.remove(g)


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
    init = c.request('initialize', {'protocolVersion': '1999-01-01', 'capabilities': {},
                                    'clientInfo': {'name': 'test', 'version': '1'}})['result']
    check('initialize: unknown protocolVersion -> newest supported', init['protocolVersion'] == '2025-06-18', init)
    check('initialize: instructions name the machine and v0.6',
          "'msx'" in init['instructions'] and 'v0.6' in init['instructions'], init['instructions'][:120])
    names = [t['name'] for t in c.call('tools/list')['tools']]
    check('default layers: Control + L0 tools listed', 'arcl_run' in names and 'arcl_screenshot' in names)
    check('default layers: L1 tools not listed', 'arcl_console_read' not in names)
    check('default layers: L2 tools not listed', 'arcl_registers' not in names)
    s, e, _ = c.tool('arcl_run', {'frames': 5, 'until_break': True})
    check('until_break accepted without L2 (no breakpoints there)', not e and s['frames_used'] == 5, s)
    check('L1 tool not exposed: JSON-RPC -32602', rpc_code(c, 'arcl_console_read') == -32602)
    check('unknown tool: JSON-RPC -32602', rpc_code(c, 'arcl_no_such_tool') == -32602)
    check('wrongly typed argument: JSON-RPC -32602', rpc_code(c, 'arcl_run', {'frames': '5'}) == -32602)
    s, e, _ = c.tool('arcl_run', {'frames': 5, 'text_match': 'x'})
    check('text_match refused without L1', e and code(s) == 'layer_disabled' and common_ok(s), s)
    s, e, _ = c.tool('arcl_run', {'frames': 0})
    check('frames 0 refused (bad_argument, common fields)', e and code(s) == 'bad_argument' and common_ok(s), s)
    s, e, _ = c.tool('arcl_status')
    check('status: machine is msx', s['machine'] == 'msx', s)
    check('status: v0.6 fields', s['arcl_spec'] == '0.6' and s['server']['name'] == 'openmsx-arcl' and
          s['layers'] == ['control', 'l0'] and s['fps'] in (50, 60) and
          set(s['screen']) == {'width', 'height'} and 'named_states' in s['features'], s)
    check('starts paused; only the 5 frames run so far', s['state'] == 'paused' and s['running'] is False and
          s['frame'] == 5, s)
    # broken JSON: -32700 and the server carries on
    c.send_line('{"jsonrpc":"2.0","id":99,"method":')
    m = c.read_message()
    check('broken JSON line: -32700', m and m.get('error', {}).get('code') == -32700 and m.get('id') is None, m)
    check('ping after a broken line', c.call('ping') == {})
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
    check('frame unchanged while paused (Observation)', s['frame'] == f0, s)
    s, e, _ = c.tool('arcl_run', {'frames': 10, 'text_match': 'Ok'})
    check('text_match ignores text already on the screen (12.3)',
          s['stop_reason'] == 'frames' and s['frames_used'] == 10, s)

    # acceptance 6: crop + scale
    if NO_GPU:
        s, e, imgs = c.tool('arcl_screenshot', {'w': 64, 'h': 16})
        check('no renderer: arcl_screenshot answers with a clean error', e and code(s) == 'unsupported', s)
        for n in ['screenshot crop+scale size', 'screenshot reports source size and crop',
                  'grid lines drawn', 'too large screenshot refused', 'screenshot saved under the root']:
            skip(n)
    else:
        screenshot_checks(c)
    s, e, _ = c.tool('arcl_screenshot', {'path': '../x.png'})
    check('path traversal refused', e and code(s) == 'path_denied' and 'path' in message(s), s)

    # L1
    s, e, _ = c.tool('arcl_console_read')
    check('console_read SCREEN 0 lines', s['lines'][:2] == ['ARCL TEST SHELL', 'Ok'] and s['cursor']['row'] == 2
          and s['text'].startswith('ARCL TEST SHELL\nOk'), s)
    s, e, _ = c.tool('arcl_command', {'command': 'HELLO'})
    check('arcl_command output', s.get('output') == ['ECHO: HELLO'] and s['stop_reason'] == 'text_match', s)
    s, e, _ = c.tool('arcl_command', {'command': 'WAIT'})
    check('arcl_command waits for a slow command', s.get('output') == ['ECHO: WAIT'] and s['frames_used'] > 60, s)
    for i in range(12):  # scroll the screen
        s, e, _ = c.tool('arcl_command', {'command': 'LINE%d' % i})
    check('arcl_command output after scrolling', s.get('output') == ['ECHO: LINE11'], s)

    # acceptance 7: input state; key names (spec 12.6)
    c.tool('arcl_key', {'key': 'Shift', 'action': 'press'})
    c.tool('arcl_run', {'frames': 2})
    s, e, _ = c.tool('arcl_input_state')
    check('pressed key visible in input_state (lower case)', s['keys'] == ['shift'] and 'shift' in s['matrix_keys'], s)
    c.tool('arcl_key', {'key': 'SHIFT', 'action': 'release'})
    s, e, _ = c.tool('arcl_input_state')
    check('released key gone', s['keys'] == [] and 'shift' not in s['matrix_keys'], s)
    s, e, _ = c.tool('arcl_key', {'key': 'NOSUCHKEY'})
    check('unknown key refused (unknown_key)', e and code(s) == 'unknown_key', s)
    s, e, _ = c.tool('arcl_key', {'key': 'ENTER', 'action': 'press'})
    check('alias enter -> return', s.get('pressed') == ['return'], s)
    s, e, _ = c.tool('arcl_key', {'key': ['f6', 'minus'], 'action': 'press'})
    s2, _, _ = c.tool('arcl_input_state')
    check('f6 = shift + f1, symbol key of the layout (minus)', s.get('pressed') == ['f6', 'minus'] and
          all(k in s2['matrix_keys'] for k in ('shift', 'f1', 'minus')), (s, s2))
    c.tool('arcl_clear_input')
    s, e, _ = c.tool('arcl_key', {'key': 'a'})
    check('tap: default 1 frame, frames_used == frames', not e and s['frames_used'] == 1 and s['tapped'] == ['a'], s)
    c.tool('arcl_key', {'key': 'return'})  # (the shell got an 'a': finish that line)
    c.tool('arcl_run', {'frames': 30})
    s, e, _ = c.tool('arcl_joypad', {'port': 0, 'button': 'up', 'action': 'press'})
    check('joypad press (port 0, button)', not e and s['port'] == 0 and s['held'] == ['up'], s)
    s, e, _ = c.tool('arcl_joypad', {'port': 1, 'buttons': ['up', 'a'], 'action': 'press'})
    check('joypad old form (buttons, port 1 = A)', not e and s['port'] == 0 and sorted(s['held']) == ['a', 'up'], s)
    s, e, _ = c.tool('arcl_input_state')
    check('joypad held in input_state', sorted(s['joypad'][0]) == ['a', 'up'] and s['devices'][0] == 'msxjoystick1', s)
    s, e, _ = c.tool('arcl_clear_input')
    s, e, _ = c.tool('arcl_input_state')
    check('clear_input releases joypad', s['joypad'][0] == [], s)
    f0 = c.tool('arcl_status')[0]['frame']
    s, e, _ = c.tool('arcl_mouse', {'port': 1, 'dx': 3, 'dy': -2})
    check('mouse move does not advance time', not e and c.tool('arcl_status')[0]['frame'] == f0 and
          'frames_used' not in s, s)
    s, e, _ = c.tool('arcl_mouse', {'port': 'B', 'dx': 10, 'button': 'left', 'action': 'tap', 'frames': 3})
    check('mouse tap (plugged automatically)', not e and s['frames_used'] == 3 and s['port'] == 1, s)
    s, e, _ = c.tool('arcl_input_state')
    check('mouse in port 1, button released after tap',
          s['devices'][1] == 'mouse' and s['mouse'] == {'port': 1, 'buttons': []}, s)
    s, e, _ = c.tool('arcl_type', {'text': 'X\u6f22\n'})
    check('type: typed and dropped counts', not e and s['typed'] == 2 and s['dropped'] == 1 and
          s['frames_used'] > 0, s)
    c.tool('arcl_run', {'frames': 30})

    # macro: input + run + observation in one call; failure stops and reports (12.7)
    s, e, imgs = c.tool('arcl_input_macro', {'steps': [
        {'tool': 'arcl_type', 'args': {'text': 'MACRO\n'}},
        {'tool': 'arcl_run', 'args': {'frames': 30}},
        {'tool': 'arcl_console_read'},
    ] + ([] if NO_GPU else [{'tool': 'arcl_screenshot', 'args': {'w': 64, 'h': 32}}])})
    lines = s['results'][2]['lines'] if not e else []
    # (C-BIOS sometimes doubles the first typed key after earlier typing: "ECHO: MMACRO")
    check('macro runs all steps', not e and s['steps_completed'] == (3 if NO_GPU else 4) and
          any(l.startswith('ECHO: ') and l.endswith('MACRO') for l in lines)
          and s['frames_used'] == s['results'][0]['frames_used'] + 30, s)
    if NO_GPU:
        skip('macro returns the screenshot image')
    else:
        check('macro returns the screenshot image', len(imgs) == 1 and png_size(imgs[0]) == (64, 32))
    s, e, _ = c.tool('arcl_input_macro', {'steps': [
        {'tool': 'arcl_run', 'args': {'frames': 1}},
        {'tool': 'arcl_key', 'args': {'key': 'BAD'}},
        {'tool': 'arcl_run', 'args': {'frames': 1}},
    ]})
    check('macro stops at the failing step', e and s['steps_completed'] == 1 and s['failed_step'] == 1 and
          len(s['results']) == 2 and code(s) == 'unknown_key', s)
    s, e, _ = c.tool('arcl_input_macro', {'steps': [{'tool': 'arcl_run', 'args': {'frames': 40000}}]})
    check('macro frame limit', e and code(s) == 'limit_exceeded' and 'max' in message(s), s)
    s, e, _ = c.tool('arcl_input_macro', {'steps': [{'tool': 'arcl_run', 'args': {'frames': 1}}, {'tool': 'arcl_reset'}]})
    check('macro refuses non-input tools before running any step', e and s['failed_step'] == 1 and
          s['steps_completed'] == 0 and s['frames_used'] == 0, s)
    s, e, _ = c.tool('arcl_input_macro', {'steps': [{'tool': 'arcl_run', 'frames': 2}, {'op': 'run', 'frames': 3}]})
    check('macro old step forms (flat args, op) still accepted', not e and s['frames_used'] == 5, s)

    # acceptance 3: save -> act -> load -> same act gives the same picture (12.9)
    def act():
        s1, _, _ = c.tool('arcl_input_macro', {'steps': [
            {'tool': 'arcl_type', 'args': {'text': 'SAME\n'}},
            {'tool': 'arcl_joypad', 'args': {'button': 'right', 'frames': 7}},
            {'tool': 'arcl_run', 'args': {'frames': 23}},
        ]})
        if NO_GPU:  # compare the text screen instead of the picture
            s2, _, _ = c.tool('arcl_console_read')
            return s1['frames_used'], s2['frame'], '\n'.join(s2['lines'])
        s2, _, im = c.tool('arcl_screenshot')
        return s1['frames_used'], s2['frame'], png_pixels(im[0])[3]
    if not NO_GPU:
        shot0 = png_pixels(c.tool('arcl_screenshot')[2][0])[3]
    s, e, _ = c.tool('arcl_save_state', {'slot': 'arcltest'})
    savestates.add(s.get('path', ''))
    fsave = s['frame']
    check('save_state (slot)', not e and s['slot'] == 'arcltest' and s['path'].endswith('arcltest.oms'), s)
    u1, fr1, img1 = act()
    s, e, _ = c.tool('arcl_load_state', {'slot': 'arcltest'})
    check('load_state restores the frame number', not e and s['frame'] == fsave and s['slot'] == 'arcltest', s)
    if NO_GPU:
        skip('screenshot right after load_state')
    else:
        s, e, im = c.tool('arcl_screenshot')
        check('screenshot right after load_state shows the saved picture (12.8)',
              not e and im and png_pixels(im[0])[3] == shot0, s)
    u2, fr2, img2 = act()
    check('same inputs after load: same frames', (u1, fr1) == (u2, fr2), (u1, fr1, u2, fr2))
    check('same inputs after load: identical %s' % ('text screen' if NO_GPU else 'picture'),
          img1 == img2)
    s, e, _ = c.tool('arcl_save_state', {'name': 'arcltest'})
    check('save_state: old argument name still accepted', not e and s['slot'] == 'arcltest', s)
    s, e, _ = c.tool('arcl_save_state', {'path': 'states/arcl_test_state.oms'})
    savestates.add(s.get('path', ''))
    fpath = s['frame']
    check('save_state (path under the root)', not e and os.path.exists(s['path']) and 'slot' not in s, s)
    c.tool('arcl_run', {'frames': 5})
    s, e, _ = c.tool('arcl_load_state', {'path': 'states/arcl_test_state.oms'})
    check('load_state (path)', not e and s['frame'] == fpath, s)
    s, e, _ = c.tool('arcl_load_state', {'slot': 'arcl_no_such_state'})
    check('load_state of an unknown slot: not_found', e and code(s) == 'not_found', s)
    s, e, _ = c.tool('arcl_save_state', {'slot': 'bad name'})
    check('save_state with a bad slot name: bad_argument', e and code(s) == 'bad_argument', s)
    s, e, _ = c.tool('arcl_save_state', {'path': '../escape.oms'})
    check('save_state path outside the root: path_denied', e and code(s) == 'path_denied', s)

    # acceptance 4: screenshots while running continuously
    s, e, _ = c.tool('arcl_resume')
    check('resume: running', s['state'] == 'running' and s['running'] is True, s)
    if NO_GPU:
        skip('screenshots while running')
    else:
        ok, bad = True, None
        for _ in range(5):
            s, e, imgs = c.tool('arcl_screenshot')
            good = not e and png_size(imgs[0]) == (s['source_width'], s['source_height'])
            if not good:
                bad = s
            ok = ok and good
        check('screenshots while running', ok, bad)
    s, e, _ = c.tool('arcl_pause')
    check('pause: paused', s['state'] == 'paused', s)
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
    s, e, _ = c.tool('arcl_status')
    check('status: layers control, l0, l1, l2 (l3/l4 have no tools)', s['layers'] == ['control', 'l0', 'l1', 'l2'], s)
    c.tool('arcl_run', {'frames': 500})
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': '0x4036'})
    bp_exec = s['id']
    check('add exec breakpoint', not e and s['breakpoint']['type'] == 'exec' and
          s['breakpoint']['address'] == '0x4036', s)
    s, e, _ = c.tool('arcl_type', {'text': 'AB\n'})
    check('without until_break a hit does not stop arcl_type (12.3)', s['stop_reason'] == 'frames' and
          s['typed'] == 3, s)
    c.tool('arcl_run', {'frames': 30})
    s, e, _ = c.tool('arcl_type', {'text': 'AB\n', 'until_break': True})
    b = s.get('break', {})
    check('until_break: a hit stops arcl_type too', s['stop_reason'] == 'breakpoint' and
          b.get('pc') == '0x4036' and b.get('type') == 'exec' and b.get('id') == bp_exec and
          b.get('is_write') is False and isinstance(b.get('description'), str), s)
    s, e, _ = c.tool('arcl_registers')
    check('registers at the breakpoint', s['registers']['pc'] == '0x4036' and s['instruction'].startswith('xor'), s)
    check('not halted at the breakpoint', s['halted'] is False, s)
    s, e, _ = c.tool('arcl_step')
    check('step one instruction', s['registers']['pc'] == '0x4037' and s['steps'] == 1 and
          s['stop_reason'] == 'step', s)
    s, e, _ = c.tool('arcl_disasm', {'count': 3})
    check('disasm from PC', s['lines'][0]['address'] == '0x4037' and s['lines'][0].get('pc') and
          s['lines'][0]['text'].startswith('ld') and s['lines'][0]['bytes'] == '12', s)
    s2, e2, _ = c.tool('arcl_disasm', {'address': s['lines'][1]['address'], 'count': 1})
    check('an output address is a valid input address (12.4)', not e2 and
          s2['lines'][0]['address'] == s['lines'][1]['address'], s2)
    s, e, _ = c.tool('arcl_read_mem', {'address': 'C000h', 'length': 2})
    check('read_mem sees the typed line (data, lower case)', s['data'] == '4142' and s['address'] == '0xc000', s)
    for form in ('0xC000', '$c000', '#C000', 49152):
        s, e, _ = c.tool('arcl_read_mem', {'address': form, 'length': 2})
        check('address form %r' % (form,), not e and s['data'] == '4142', s)
    for bad in ('C000', '4036', '0100'):
        s, e, _ = c.tool('arcl_read_mem', {'address': bad, 'length': 2})
        check('bare address string %r refused (12.4)' % bad, e and code(s) == 'bad_argument', s)
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'remove', 'bp_id': bp_exec})
    check('remove with the old name bp_id', not e and s['removed'] == bp_exec, s)
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': ANSWER})
    s, e, _ = c.tool('arcl_run', {'frames': 60, 'until_break': True})
    check('run to the next breakpoint', s['stop_reason'] == 'breakpoint' and s['break']['pc'] == '0x4054', s)
    s, e, _ = c.tool('arcl_step')
    check('step to the call', s['registers']['pc'] == '0x%04x' % CALL_PUTS and s['instruction'].startswith('call'), s)
    s, e, _ = c.tool('arcl_step', {'over': True})
    check('step over the call', s['registers']['pc'] == '0x%04x' % (CALL_PUTS + 3) and
          s['stop_reason'] == 'step', s)
    s, e, _ = c.tool('arcl_stack', {'count': 2})
    check('stack', len(s['words']) == 2 and s['sp'] == s['words'][0]['address'], s)
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'clear'})
    check('clear breakpoints', s['breakpoints'] == [], s)
    c.tool('arcl_run', {'frames': 30})  # back to the prompt (C-BIOS drops keys typed while printing)

    # step over a call with a user breakpoint inside it (until_break: reported as a breakpoint)
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': ANSWER})
    c.tool('arcl_type', {'text': 'S\n', 'until_break': True})
    c.tool('arcl_step')
    dis, _, _ = c.tool('arcl_disasm', {'count': 1})
    puts = int(dis['lines'][0]['text'].split('#')[-1], 16)  # "call #xxxx"
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': puts})
    s, e, _ = c.tool('arcl_step', {'over': True, 'until_break': True})
    check('step over: a user breakpoint inside reports breakpoint + break', s['stop_reason'] == 'breakpoint' and
          s['break']['pc'] == '0x%04x' % puts, s)
    c.tool('arcl_breakpoint', {'action': 'clear'})
    c.tool('arcl_run', {'frames': 30})

    # watchpoints: memory write, with the writer and the value
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'type': 'write', 'address': '0xC000', 'length': 4})
    s, e, _ = c.tool('arcl_input_macro', {'until_break': True, 'steps': [
        {'tool': 'arcl_type', 'args': {'text': 'Z'}}, {'tool': 'arcl_run', 'args': {'frames': 30}}]})
    check('a hit ends the macro', s.get('stop_reason') == 'breakpoint' and
          s['steps_completed'] == len(s['results']), s)
    b = s.get('break', {})
    check('write watchpoint: value, address and writer', s['stop_reason'] == 'breakpoint' and
          b.get('value') == '0x5a' and b.get('address') == '0xc000' and b.get('pc') == '0x4032' and
          b.get('is_write') is True and b.get('size') == 1 and
          b.get('instruction', '').startswith('ld') and 'write of 0x5a' in b.get('description', ''), s)
    s, e, _ = c.tool('arcl_run', {'frames': 30})
    check('without until_break hits are ignored', s['stop_reason'] == 'frames', s)
    c.tool('arcl_breakpoint', {'action': 'clear'})
    # I/O watchpoint: the BIOS reads the keyboard row (port A9h) every interrupt
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'type': 'read', 'space': 'io', 'address': '0xA9'})
    s, e, _ = c.tool('arcl_run', {'frames': 10, 'until_break': True})
    b = s.get('break', {})
    check('I/O read watchpoint', s['stop_reason'] == 'breakpoint' and b.get('space') == 'io' and
          b.get('address') == '0xa9' and 'read of' in b.get('description', ''), s)
    check('a hit stops within the frame', s['frames_used'] <= 1, s)
    c.tool('arcl_breakpoint', {'action': 'clear'})

    # memory / registers write
    s, e, _ = c.tool('arcl_write_mem', {'address': 0xC100, 'data': '11 22 33'})
    s, e, _ = c.tool('arcl_read_mem', {'address': 0xC100, 'length': 3})
    check('write_mem / read_mem', s['data'] == '112233', s)
    s, e, _ = c.tool('arcl_write_mem', {'address': '0xc100', 'data_hex': 'aabb'})
    s, e, _ = c.tool('arcl_read_mem', {'address': 0xC100, 'length': 2})
    check('write_mem: old name data_hex', s['data'] == 'aabb', s)
    s, e, _ = c.tool('arcl_write_mem', {'address': 0, 'data': [1], 'space': 'VRAM'})
    s, e, _ = c.tool('arcl_read_mem', {'address': 0, 'length': 1, 'space': 'VRAM'})
    check('other spaces (VRAM)', s['data'] == '01', s)
    s, e, _ = c.tool('arcl_read_mem', {'address': 0, 'space': 'nosuch'})
    check('unknown space refused', e and code(s) == 'not_found', s)
    s, e, _ = c.tool('arcl_write_registers', {'registers': {'bc': '0x1234', 'a': 0x56}})
    check('write_registers', s['registers']['bc'] == '0x1234' and s['registers']['af'].startswith('0x56'), s)
    s, e, _ = c.tool('arcl_write_registers', {'registers': {'a': 0x56, 'xyz': 1}})
    check('unknown register refused, nothing written', e and code(s) == 'bad_argument', s)

    # audio (spec 12.8): silence, then a PSG tone set through the I/O ports
    s, e, _ = c.tool('arcl_audio_record', {'frames': 10})
    check('audio_record: silence', not e and s['frames_used'] == 10 and s['silent'] is True and
          s['first_sound_sample'] is None and s['peak'] == 0 and s['rate'] > 0 and s['samples'] > 0, s)
    for reg, val in ((0, 0x40), (1, 0), (7, 0xBE), (8, 0x0F)):  # tone A on, volume 15
        c.tool('arcl_write_mem', {'space': 'ioports', 'address': 0xA0, 'data': '%02x' % reg})
        c.tool('arcl_write_mem', {'space': 'ioports', 'address': 0xA1, 'data': '%02x' % val})
    s, e, _ = c.tool('arcl_audio_record', {'frames': 10, 'path': 'arcl_test_tone.wav'})
    check('audio_record: a tone, saved as WAV under the root', not e and s['silent'] is False and
          s['peak'] > 0.05 and s['rms'] > 0.01 and isinstance(s['first_sound_sample'], int) and
          os.path.exists(s['path']), s)
    if not e and os.path.exists(s.get('path', '')):
        os.remove(s['path'])
    c.tool('arcl_write_mem', {'space': 'ioports', 'address': 0xA0, 'data': '08'})
    c.tool('arcl_write_mem', {'space': 'ioports', 'address': 0xA1, 'data': '00'})
    s, e, _ = c.tool('arcl_audio_record', {'path': 'x.wav'})
    check('audio_record needs frames', e and code(s) == 'bad_argument', s)

    # breakpoints survive a state load
    s, e, _ = c.tool('arcl_save_state', {'slot': 'arcltest'})
    savestates.add(s.get('path', ''))
    s, e, _ = c.tool('arcl_breakpoint', {'action': 'add', 'address': DONE})
    c.tool('arcl_load_state', {'slot': 'arcltest'})
    s, e, _ = c.tool('arcl_type', {'text': 'Q\n', 'until_break': True})
    check('breakpoint still active after load_state', s['stop_reason'] == 'breakpoint' and
          s['break']['pc'] == '0x4036', s)
    s, e, _ = c.tool('arcl_status')
    check('status has the last break', s['last_break']['pc'] == '0x4036', s)

    # spec 12.3: a hit while free running stops the machine; status and
    # pause carry it as 'break' (JIFFY 0xFC9E is written by every interrupt)
    c.tool('arcl_breakpoint', {'action': 'clear'})
    c.tool('arcl_breakpoint', {'action': 'add', 'type': 'write', 'address': '0xfc9e'})
    c.tool('arcl_resume')
    time.sleep(0.5)
    s, e, _ = c.tool('arcl_status')
    p, pe, _ = c.tool('arcl_pause')
    check('free-run hit stops the machine, status and pause carry break',
          s['state'] == 'paused' and s.get('break', {}).get('address') == '0xfc9e' and
          p.get('break', {}).get('id') == s['break']['id'], (s.get('state'), s.get('break'), p.get('break')))
    s, e, _ = c.tool('arcl_run', {'frames': 1})
    s, e, _ = c.tool('arcl_status')
    check('break is gone once time advances', 'break' not in s and 'last_break' in s, s.get('break'))
    c.tool('arcl_breakpoint', {'action': 'clear'})
    c.close()

    for f in savestates:  # (~/.openMSX/... or Documents\openMSX\... on Windows)
        remove_state(f)
    print('FAILS %d' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
