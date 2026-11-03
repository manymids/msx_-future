#!/usr/bin/env python3
"""Copies a Windows PE executable and sets its subsystem (like
'editbin /SUBSYSTEM:...', but works for MSVC and MinGW builds alike).

Used to make openmsx-mcp.exe: the same program as openmsx.exe, but a
console-subsystem exe, so that its stdin/stdout (the ARCL MCP channel) are
always connected, also when it is started from a terminal.

Usage: pe_subsystem.py <in.exe> <out.exe> console|windows
"""
import struct
import sys

SUBSYSTEMS = {'windows': 2, 'console': 3}


def main(src, dst, kind):
    data = bytearray(open(src, 'rb').read())
    if data[:2] != b'MZ':
        sys.exit('%s: not an MZ executable' % src)
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    if data[pe:pe + 4] != b'PE\0\0':
        sys.exit('%s: no PE header' % src)
    opt = pe + 24                       # optional header
    magic = struct.unpack_from('<H', data, opt)[0]
    if magic not in (0x10B, 0x20B):     # PE32 / PE32+
        sys.exit('%s: unknown optional header magic %#x' % (src, magic))
    # Subsystem is at offset 68 in both PE32 and PE32+; the checksum
    # (offset 64) is zeroed: it is not checked for executables.
    struct.pack_into('<H', data, opt + 68, SUBSYSTEMS[kind])
    struct.pack_into('<I', data, opt + 64, 0)
    open(dst, 'wb').write(data)


if __name__ == '__main__':
    if len(sys.argv) != 4 or sys.argv[3] not in SUBSYSTEMS:
        sys.exit(__doc__)
    main(*sys.argv[1:])
