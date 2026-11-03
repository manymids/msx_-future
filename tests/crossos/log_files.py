#!/usr/bin/env python3
"""Moves small files through a CI log (for environments that can read the
job log but not download artifacts).

  log_files.py dump FILE...        print each file as base64 between markers
  log_files.py extract LOG OUTDIR  write the files found in a saved job log
"""
import base64
import os
import re
import sys

BEGIN, END = '=====BEGIN-FILE ', '=====END-FILE'


def dump(paths):
    for p in paths:
        data = base64.b64encode(open(p, 'rb').read()).decode()
        print(BEGIN + os.path.basename(p))
        for i in range(0, len(data), 76):
            print(data[i:i + 76])
        print(END, flush=True)


def extract(log, outdir):
    os.makedirs(outdir, exist_ok=True)
    name, chunks = None, []
    for line in open(log, encoding='utf-8', errors='replace'):
        # GitHub log lines: '<job>\t<step>\t<timestamp> <text>'
        text = line.rstrip('\n').split('\t')[-1]
        text = re.sub(r'^\S+Z ', '', text)
        if text.startswith(BEGIN):
            name, chunks = text[len(BEGIN):].strip(), []
        elif text.startswith(END) and name:
            with open(os.path.join(outdir, name), 'wb') as f:
                f.write(base64.b64decode(''.join(chunks)))
            print('extracted %s' % name)
            name = None
        elif name:
            chunks.append(text.strip())


if __name__ == '__main__':
    if len(sys.argv) >= 3 and sys.argv[1] == 'dump':
        dump(sys.argv[2:])
    elif len(sys.argv) == 4 and sys.argv[1] == 'extract':
        extract(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
