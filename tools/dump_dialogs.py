"""Lists the DIALOG resources of a PE file: dialog id, caption, then each control: id, class, text."""
import struct, sys, pefile

def sz(b, p):
    """resource string or ordinal at p -> (value, new p)"""
    w = struct.unpack_from('<H', b, p)[0]
    if w == 0xFFFF:
        return f'#{struct.unpack_from("<H", b, p + 2)[0]}', p + 4
    e = p
    while struct.unpack_from('<H', b, e)[0]: e += 2
    return b[p:e].decode('utf-16-le'), e + 2

CLS = {'#128': 'Button', '#129': 'Edit', '#130': 'Static', '#131': 'ListBox', '#132': 'ScrollBar', '#133': 'ComboBox'}
pe = pefile.PE(sys.argv[1])
want = sys.argv[2] if len(sys.argv) > 2 else None
for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
    if t.id != 5: continue
    for d in t.directory.entries:
        e = d.directory.entries[0].data.struct
        b = pe.get_data(e.OffsetToData, e.Size)
        ex = struct.unpack_from('<HH', b, 0) == (1, 0xFFFF)
        if ex:
            n = struct.unpack_from('<H', b, 16)[0]; p = 26
        else:
            style, = struct.unpack_from('<I', b, 0); n = struct.unpack_from('<H', b, 8)[0]; p = 18
        menu, p = sz(b, p); cls, p = sz(b, p); cap, p = sz(b, p)
        style = struct.unpack_from('<I', b, 12 if ex else 0)[0]
        if style & 0x40:  # DS_SETFONT
            p += 6 if ex else 2
            _, p = sz(b, p)
        ctrls = []
        for i in range(n):
            p = (p + 3) & ~3
            if ex:
                cid = struct.unpack_from('<I', b, p + 20)[0]; p += 24
            else:
                cid = struct.unpack_from('<H', b, p + 16)[0]; p += 18
            c, p = sz(b, p); txt, p = sz(b, p)
            extra = struct.unpack_from('<H', b, p)[0]; p += 2 + extra
            ctrls.append((cid, CLS.get(c, c), txt))
        did = d.id if d.id is not None else str(d.name)
        if want and want.lower() not in (cap + ' '.join(x[2] for x in ctrls)).lower(): continue
        print(f'DIALOG {did} "{cap}"')
        for cid, c, txt in ctrls:
            if txt or c != 'Static': print(f'   {cid:6} {c:10} {txt[:60]!r}')
