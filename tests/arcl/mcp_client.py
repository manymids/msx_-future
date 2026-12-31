#!/usr/bin/env python3
"""Minimal MCP (stdio) client for testing the openMSX ARCL server (spec v0.6)."""
import base64
import glob
import json
import os
import shutil
import subprocess
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))


def find_openmsx():
    """The most recently built openMSX: derived/*/bin/openmsx (Linux),
    derived/*/install/openmsx-mcp.exe or openmsx.exe (Windows MSVC),
    derived/*/bindist/install/openmsx.exe (MinGW)."""
    d = os.path.join(HERE, '..', '..', 'openMSX', 'derived', '*')
    if os.name == 'nt':
        pats = ['install/openmsx-mcp.exe', 'install/openmsx.exe', 'bindist/install/openmsx.exe']
    else:
        pats = ['bin/openmsx']
    cands = [c for p in pats for c in glob.glob(os.path.join(d, p))]
    return os.path.abspath(max(cands, key=os.path.getmtime)) if cands else 'openmsx'


class Client:
    def __init__(self, args, openmsx=None, stderr_path=os.devnull):
        cmd = [openmsx or find_openmsx(), '-mcp'] + args
        env = dict(os.environ)
        self.xvfb = None
        # Note: not xvfb-run, it merges stderr into stdout (the MCP channel)
        if not env.get('DISPLAY') and shutil.which('Xvfb'):
            for n in range(90, 120):
                if not os.path.exists('/tmp/.X%d-lock' % n):
                    break
            self.xvfb = subprocess.Popen(['Xvfb', ':%d' % n, '-ac', '-screen', '0', '1024x768x24'],
                                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(1.5)
            env['DISPLAY'] = ':%d' % n
        self.err = open(stderr_path, 'w')
        self.p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=self.err, text=True, bufsize=1, env=env)
        self.next_id = 1
        self.call('initialize', {'protocolVersion': '2025-06-18', 'capabilities': {},
                                 'clientInfo': {'name': 'test', 'version': '1'}})
        self.notify('notifications/initialized')

    def notify(self, method, params=None):
        self.p.stdin.write(json.dumps({'jsonrpc': '2.0', 'method': method,
                                       'params': params or {}}) + '\n')
        self.p.stdin.flush()

    def call(self, method, params=None, timeout=300):
        msg = self.request(method, params, timeout)
        if 'error' in msg:
            raise RuntimeError('%s: %s' % (method, msg['error']))
        return msg['result']

    def send_line(self, line):
        """Sends a raw line (e.g. broken JSON)."""
        self.p.stdin.write(line + '\n')
        self.p.stdin.flush()

    def read_message(self, timeout=60):
        """The next message from the server (None on timeout)."""
        box = []
        t = threading.Thread(target=lambda: box.append(self.p.stdout.readline()))
        t.start()
        t.join(timeout)
        return json.loads(box[0]) if box and box[0] else None

    def request(self, method, params=None, timeout=300):
        """The whole JSON-RPC reply (result or error), without raising on an error."""
        i = self.next_id
        self.next_id += 1
        self.p.stdin.write(json.dumps({'jsonrpc': '2.0', 'id': i, 'method': method,
                                       'params': params or {}}) + '\n')
        self.p.stdin.flush()
        result = {}

        def read():
            while True:
                line = self.p.stdout.readline()
                if not line:
                    result['eof'] = True
                    return
                msg = json.loads(line)
                if msg.get('id') == i:
                    result['msg'] = msg
                    return
        t = threading.Thread(target=read)
        t.start()
        t.join(timeout)
        if 'msg' not in result:
            raise RuntimeError('no reply to %s (%s)' % (method, 'eof' if result else 'timeout'))
        return result['msg']

    def tool(self, name, args=None):
        """Returns (structuredContent, isError, images)."""
        r = self.call('tools/call', {'name': name, 'arguments': args or {}})
        imgs = [base64.b64decode(c['data']) for c in r['content'] if c['type'] == 'image']
        return r['structuredContent'], r['isError'], imgs

    def close(self):
        try:
            self.p.stdin.close()
            self.p.wait(30)
        except Exception:
            self.p.kill()
        if self.xvfb:
            self.xvfb.terminate()
            self.xvfb.wait()
