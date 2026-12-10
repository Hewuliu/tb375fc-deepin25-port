import os, struct, sys

ROOT = '/opt/teeiroot'
SEARCH = [ROOT + '/system/lib64', ROOT + '/vendor/lib64']
START = ROOT + '/vendor/lib64/hw/gf_fingerprint.default.so'


def needed(path):
    with open(path, 'rb') as f:
        d = f.read()
    if d[:4] != b'\x7fELF' or d[4] != 2:
        raise SystemExit('not ELF64: ' + path)
    e_shoff = struct.unpack_from('<Q', d, 0x28)[0]
    e_shentsize, e_shnum = struct.unpack_from('<HH', d, 0x3a)
    secs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        name, typ, flags, addr, offset, size, link, info, align, entsize = struct.unpack_from('<IIQQQQIIQQ', d, off)
        secs.append((typ, offset, size, link))
    out = []
    for typ, offset, size, link in secs:
        if typ != 6:  # SHT_DYNAMIC
            continue
        stroff = secs[link][1]
        for j in range(0, size, 16):
            tag, val = struct.unpack_from('<qQ', d, offset + j)
            if tag == 0:
                break
            if tag == 1:  # DT_NEEDED
                end = d.index(b'\0', stroff + val)
                out.append(d[stroff + val:end].decode())
    return out


def find(name):
    for dd in SEARCH:
        p = os.path.join(dd, name)
        if os.path.exists(p):
            return p
    return None


seen = {}
missing = []


def walk(path, parent):
    for n in needed(path):
        if n in seen:
            continue
        p = find(n)
        seen[n] = (p, parent)
        if p is None:
            missing.append((n, parent))
            continue
        walk(p, n)


walk(START, 'gf_fingerprint.default.so')
print('NEEDED closure (%d libs):' % len(seen))
for n in sorted(seen):
    p, parent = seen[n]
    print('  %-60s %s  (from %s)' % (n, p if p else 'MISSING', parent))
if missing:
    print('MISSING libs:')
    for n, parent in missing:
        print('  %s  (needed by %s)' % (n, parent))
    sys.exit(1)
print('all NEEDED libs present')
