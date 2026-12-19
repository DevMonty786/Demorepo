"""Independent (non-shared-code) PE builder / reader used only by the tests."""
import struct

def u16(b, o): return struct.unpack_from('<H', b, o)[0]
def u32(b, o): return struct.unpack_from('<I', b, o)[0]
def align(v, a): return (v + a - 1) // a * a

def build_rsrc(res, base_rva):
    """res: dict {(type, name, lang): bytes}; type/name are int or str."""
    def key(k):  # named first (upper-case), then ids
        return (0, k.upper()) if isinstance(k, str) else (1, k)
    types = sorted({t for t, _, _ in res}, key=key)
    blob = bytearray(); strings = []; fixups = []
    def alloc(n, al=4):
        while len(blob) % al: blob.append(0)
        off = len(blob); blob.extend(b'\0' * n); return off
    def dir_(entries_keys, child_fn):
        n_named = sum(isinstance(k, str) for k in entries_keys)
        d = alloc(16 + 8 * len(entries_keys))
        struct.pack_into('<HH', blob, d + 12, n_named, len(entries_keys) - n_named)
        for i, k in enumerate(entries_keys):
            e = d + 16 + 8 * i
            if isinstance(k, str): strings.append((e, k))
            else: struct.pack_into('<I', blob, e, k)
            child_fn(e, k)
        return d
    datas = []
    def level0(e, t):
        names = sorted({n for tt, n, _ in res if tt == t}, key=key)
        def level1(e1, n):
            langs = sorted(l for tt, nn, l in res if tt == t and nn == n)
            def level2(e2, l):
                de = alloc(16); struct.pack_into('<I', blob, e2 + 4, de)
                datas.append((de, res[(t, n, l)]))
            d = dir_(langs, level2)
            struct.pack_into('<I', blob, e1 + 4, 0x80000000 | d)
        d = dir_(names, level1)
        struct.pack_into('<I', blob, e + 4, 0x80000000 | d)
    dir_(types, level0)
    for e, s in strings:
        off = alloc(2 + 2 * len(s), 2)
        struct.pack_into('<H', blob, off, len(s))
        blob[off + 2:off + 2 + 2 * len(s)] = s.encode('utf-16-le')
        struct.pack_into('<I', blob, e, 0x80000000 | off)
    for de, data in datas:
        off = alloc(len(data), 4); blob[off:off + len(data)] = data
        struct.pack_into('<III', blob, de, base_rva + off, len(data), 0)
    return bytes(blob)

def build_pe(res, marker=b'Wine builtin DLL', rsrc_in_middle=True, is64=True):
    FA, SA = 0x200, 0x1000
    text = (b'\xC3' + bytes(range(1, 200))).ljust(0x200, b'\0')
    data = b'DATASECTION'.ljust(0x200, b'\xAA')
    reloc = b'RELOCDATA'.ljust(0x200, b'\xBB')
    rsrc_va = 0x3000
    rsrc = build_rsrc(res, rsrc_va)
    rsrc_raw = rsrc.ljust(align(len(rsrc), FA), b'\0')
    secs = [('.text', 0x1000, text, 0x60000020), ('.data', 0x2000, data, 0xC0000040)]
    if rsrc_in_middle:
        reloc_va = align(rsrc_va + len(rsrc), SA)
        secs += [('.rsrc', rsrc_va, rsrc_raw, 0x40000040), ('.reloc', reloc_va, reloc, 0x42000040)]
        rsrc_len = len(rsrc)
    else:
        secs += [('.reloc', 0x3000, reloc, 0x42000040)]
        rsrc_va = 0x4000; rsrc = build_rsrc(res, rsrc_va); rsrc_raw = rsrc.ljust(align(len(rsrc), FA), b'\0')
        secs += [('.rsrc', rsrc_va, rsrc_raw, 0x40000040)]
        rsrc_len = len(rsrc)
    opt_size = 240 if is64 else 224
    hdr_size = 0x400
    out = bytearray(hdr_size)
    out[0:2] = b'MZ'; struct.pack_into('<I', out, 0x3c, 0x80)
    out[0x40:0x40 + len(marker)] = marker
    pe = 0x80
    out[pe:pe + 4] = b'PE\0\0'
    struct.pack_into('<HHIIIHH', out, pe + 4, 0x8664 if is64 else 0x14c, len(secs), 0, 0, 0, opt_size, 0x2022)
    o = pe + 24
    struct.pack_into('<H', out, o, 0x20b if is64 else 0x10b)
    ptr = hdr_size; hdrs = []
    for name, va, raw, ch in secs:
        hdrs.append((name, va, len(raw) if name != '.rsrc' else rsrc_len, len(raw), ptr, ch)); ptr += len(raw)
    last = hdrs[-1]
    size_image = align(max(h[1] + h[2] for h in hdrs), SA)
    struct.pack_into('<I', out, o + 32, SA); struct.pack_into('<I', out, o + 36, FA)
    struct.pack_into('<I', out, o + 56, size_image); struct.pack_into('<I', out, o + 60, hdr_size)
    struct.pack_into('<I', out, o + (108 if is64 else 92), 16)
    dd = o + (112 if is64 else 96)
    rs = [h for h in hdrs if h[0] == '.rsrc'][0]
    struct.pack_into('<II', out, dd + 16, rs[1], rs[2])
    st = o + opt_size
    for i, (name, va, vs, rawsz, p, ch) in enumerate(hdrs):
        struct.pack_into('<8sIIIIIIHHI', out, st + 40 * i, name.encode(), vs, va, rawsz, p, 0, 0, 0, 0, ch)
    body = b''.join(s[2] for s in secs)
    return bytes(out) + body

def parse_pe(b):
    assert b[:2] == b'MZ'
    pe = u32(b, 0x3c); assert b[pe:pe + 4] == b'PE\0\0'
    nsec = u16(b, pe + 6); optsz = u16(b, pe + 20); o = pe + 24
    is64 = u16(b, o) == 0x20b
    dd = o + (112 if is64 else 96)
    FA, SA = u32(b, o + 36), u32(b, o + 32)
    secs = []
    for i in range(nsec):
        h = pe + 24 + optsz + 40 * i
        name = b[h:h + 8].rstrip(b'\0').decode()
        vs, va, rs, rp = struct.unpack_from('<IIII', b, h + 8)
        secs.append(dict(name=name, vsize=vs, va=va, rawsize=rs, rawptr=rp, chars=u32(b, h + 36)))
    return dict(pe=pe, opt=o, is64=is64, dd=dd, FA=FA, SA=SA, secs=secs,
                size_image=u32(b, o + 56), nsec=nsec, checksum=u32(b, o + 64))

def rva2off(info, rva):
    for s in info['secs']:
        if s['va'] <= rva < s['va'] + s['rawsize']: return s['rawptr'] + rva - s['va']
    raise ValueError('rva %x unmapped' % rva)

def read_res(b):
    info = parse_pe(b); rva = u32(b, info['dd'] + 16)
    out = {}
    if not rva: return out
    base = rva2off(info, rva)
    def name_at(v):
        if v & 0x80000000:
            off = base + (v & 0x7fffffff); n = u16(b, off)
            return b[off + 2:off + 2 + 2 * n].decode('utf-16-le')
        return v
    def walk(off, lvl, path):
        nn, ni = u16(b, base + off + 12), u16(b, base + off + 14)
        for i in range(nn + ni):
            e = base + off + 16 + 8 * i
            nm, ch = u32(b, e), u32(b, e + 4)
            k = name_at(nm)
            if lvl < 2:
                assert ch & 0x80000000
                walk(ch & 0x7fffffff, lvl + 1, path + [k])
            else:
                de = base + ch
                drva, sz = u32(b, de), u32(b, de + 4)
                o = rva2off(info, drva)
                out[(path[0], path[1], k)] = bytes(b[o:o + sz])
    walk(0, 0, [])
    return out
