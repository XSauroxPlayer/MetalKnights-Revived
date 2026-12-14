"""Dump the STRINGTABLE resources of a PE file: id<TAB>text."""
import sys, pefile

pe = pefile.PE(sys.argv[1])
for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
    if t.id != 6:
        continue
    for blk in t.directory.entries:
        for lang in blk.directory.entries:
            e = lang.data.struct
            raw = pe.get_data(e.OffsetToData, e.Size)
            pos = 0
            for i in range(16):
                n = int.from_bytes(raw[pos:pos + 2], 'little'); pos += 2
                s = raw[pos:pos + 2 * n].decode('utf-16-le'); pos += 2 * n
                if s:
                    print(f'{(blk.id - 1) * 16 + i}\t{s!r}')
