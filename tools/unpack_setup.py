"""Unpacks a KnightSoft Setup installer (Metal Knights).

Usage: python tools/unpack_setup.py <Setup.exe> <output folder>

After the title string ("Metal Knights v1.81\\0" or "Metal Knights v1.64 CDROM\\0") the installer holds entries: u32 packed size, u32 size,
u16 name length, name, zlib stream. A multi-volume set (MetalKnights98CD.Zip: Setup.exe, Disk1.dat ...
Disk4.dat in the same folder) splits the last file of a volume: there the entry's name is the next volume's
file name and its packed size covers only the first part; the next volume starts with the real entry header
whose packed size covers the rest.
"""
import os
import re
import struct
import sys
import zlib


def entries(volume):
    """Yields (name, packed, size, data) for each entry header of one volume."""
    d = open(volume, 'rb').read()
    pos = 0
    if volume.lower().endswith('.exe'):
        m = re.search(rb'Metal Knights v[0-9.]+[^\0]{0,20}\0', d)
        if not m:
            sys.exit(f'{volume}: title not found')
        print('title:', m.group()[:-1].decode())
        pos = m.end()
    while pos + 10 <= len(d):
        packed, size, nlen = struct.unpack_from('<IIH', d, pos)
        start = pos + 10 + nlen
        if not (0 < nlen < 260) or start + packed > len(d):
            break
        yield d[pos + 10:start].decode('latin-1'), packed, size, d[start:start + packed]
        pos = start + packed


def unpack(setup, outdir):
    folder = os.path.dirname(os.path.abspath(setup))
    volume, pending = setup, b''
    os.makedirs(outdir, exist_ok=True)
    while volume:
        next_volume = None
        for name, packed, size, data in entries(volume):
            if re.fullmatch(r'Disk\d+\.dat', name, re.I) and os.path.exists(os.path.join(folder, name)):
                pending, next_volume = data, os.path.join(folder, name)
                break
            data, pending = pending + data, b''
            out = zlib.decompress(data)
            assert len(out) == size, name
            dst = os.path.join(outdir, name.replace('\\', os.sep))
            os.makedirs(os.path.dirname(dst) or outdir, exist_ok=True)
            with open(dst, 'wb') as f:
                f.write(out)
            print(f'{name:30} {size:9}')
        volume = next_volume


if __name__ == '__main__':
    unpack(sys.argv[1], sys.argv[2])
