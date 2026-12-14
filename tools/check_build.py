"""Says whether Metal Knights builds have computer players.

Usage: python tools/check_build.py <file or folder> ...

Zips are listed and unpacked with 7-Zip, KnightSoft installers (Setup.exe, Patch.exe) with unpack_setup.py,
into scratch/check/<n>/; nothing is run. For every Metal*.exe found: size, PE timestamp, the installer title, the
items of the "Add a Player" combo (DLGINIT of dialog 140) and whether the code references Computer.pic.
"""
import os
import re
import struct
import subprocess
import sys
import zipfile

import pefile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from unpack_setup import unpack  # noqa: E402

SEVEN_ZIP = r'C:\Program Files\7-Zip\7z.exe'


def combo_items(pe):
    items = {}
    if not hasattr(pe, 'DIRECTORY_ENTRY_RESOURCE'):
        return items
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        if t.id != 240:
            continue
        for d in t.directory.entries:
            e = d.directory.entries[0].data.struct
            b = pe.get_data(e.OffsetToData, e.Size)
            p = 0
            while p + 8 <= len(b):
                cid, msg, n = struct.unpack_from('<HHI', b, p)
                if cid == 0:
                    break
                items.setdefault(d.id, []).append(b[p + 8:p + 8 + n].rstrip(b'\0').decode('latin-1'))
                p += 8 + n
    return items


def report(exe):
    data = open(exe, 'rb').read()
    pe = pefile.PE(data=data)
    items = combo_items(pe)
    players = items.get(140, [])
    title = re.search(rb'Metal Knights v[0-9.]+', data)
    print(f'  {os.path.relpath(exe, ROOT)}: {len(data)} bytes, timestamp 0x{pe.FILE_HEADER.TimeDateStamp:08x}, '
          f'dialog 140 combo {players}, Computer.pic {"yes" if b"Computer.pic" in data else "no"}, '
          f'AI strings {len(re.findall(rb"(?i)computer", data))}')
    if title:
        print('    contains installer title', title.group().decode())


def explore(path, out):
    if os.path.isdir(path):
        for name in sorted(os.listdir(path)):
            explore(os.path.join(path, name), out)
        return
    low = path.lower()
    if low.endswith('.zip'):
        dst = os.path.join(out, 'z' + str(len(os.listdir(out))))
        os.makedirs(dst)
        subprocess.run([SEVEN_ZIP, 'x', '-y', f'-o{dst}', path], check=False, stdout=subprocess.DEVNULL)
        explore(dst, out)
    elif low.endswith('.exe'):
        data = open(path, 'rb').read()
        if re.search(rb'Metal Knights v[0-9.]+[^\0]{0,20}\0', data) and b'KnightSoft' in data:
            dst = os.path.join(out, 's' + str(len(os.listdir(out))))
            try:
                unpack(path, dst)
            except Exception as e:  # noqa: BLE001
                print('  unpack failed:', path, e)
            explore(dst, out)
        elif re.search(r'metal', os.path.basename(low)):
            report(path)


if __name__ == '__main__':
    for i, arg in enumerate(sys.argv[1:]):
        print('==', arg)
        out = os.path.join(ROOT, 'scratch', 'check', str(i))
        os.makedirs(out, exist_ok=True)
        explore(arg, out)
