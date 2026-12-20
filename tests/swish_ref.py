"""Independent reference for Pokemon SwishCrypto "main" saves (Sword/Shield, Scarlet/Violet,
Legends: Arceus), in pure Python with hashlib. Written from PKHeX's description (kwsch, GPL-3.0).
Used to make test saves and to check what the editor wrote."""
import hashlib, struct, sys

INTRO = bytes.fromhex('9EC99CD70ED33C44FB9303DCEB39B42A1947E9634BA2334416BF82A2BA6355B6'
                      '3D9DF24B5F7B6AB2621DC21B68E5C8B53A059000E8A8103DE2ECF00CB2ED4F6D')
OUTRO = bytes.fromhex('D6C01C598BC8B8CB46E153FC828C757513E045DF32693C75F059F8D9A25FB217'
                      'E08052DBEA8973997579AFCB2E8007E6F126E0030AE66FF641BF7E59C2AE55FD')
XP = bytes.fromhex('A092D10607DB32A1AE01F5C51E844FE353CA37F4A7B04DA018B7C297DA5F532B'
                   '75FA4816F8D48A6F6105F4E2FD04B5A30FFC4492CB32E61BB9B12E01B0565336'
                   'D2D1503DDE5B2E0E52FDDF2F7BCA6350A4675D2317C052E1A6307C2BB670365B'
                   '2A276933F5637B363F269BA3ED7A5300A448B3509E14A052DE7E102B1B776E')
assert len(XP) == 0x7F
SZ = {3: 1, 8: 1, 9: 2, 10: 4, 11: 8, 12: 1, 13: 2, 14: 4, 15: 8, 16: 4, 17: 8}

KMISC, KMYSTATUS = 0x1B882B09, 0xF25C070E
SV_MONEY, SV_LP, SV_BBP = 0x4F35D0DD, 0xADB4FE17, 0x66A33824
LA_MONEY = 0x3279D927


def _adv(x):
    x ^= (x << 2) & 0xFFFFFFFF
    x ^= x >> 15
    x ^= (x << 13) & 0xFFFFFFFF
    return x


def stream(key):
    s = key
    for _ in range(bin(key).count('1')):
        s = _adv(s)
    while True:
        for c in range(4):
            yield (s >> (8 * c)) & 0xFF
        s = _adv(s)


def _x(data, g):
    return bytes(b ^ next(g) for b in data)


def pad(d):
    return bytes(b ^ XP[i % 0x7F] for i, b in enumerate(d))


def digest(padded):
    return hashlib.sha256(INTRO + padded + OUTRO).digest()


def decode(raw):
    """Returns (hash ok, list of (key, type, subtype, data)) in file order."""
    body = raw[:-32]
    ok = digest(body) == raw[-32:]
    p = pad(body)
    o, out = 0, []
    while o < len(p):
        k = struct.unpack_from('<I', p, o)[0]; o += 4
        g = stream(k)
        t = p[o] ^ next(g); o += 1
        sub = None
        if t in (1, 2, 3):
            n = 0
        elif t == 4:
            n = struct.unpack('<I', _x(p[o:o + 4], g))[0]; o += 4
        elif t == 5:
            cnt = struct.unpack('<I', _x(p[o:o + 4], g))[0]; o += 4
            sub = p[o] ^ next(g); o += 1
            n = cnt * SZ[sub]
        else:
            n = SZ[t]
        if o + n > len(p):
            raise ValueError('block runs past the end')
        out.append((k, t, sub, _x(p[o:o + n], g))); o += n
    return ok, out


def encode(blocks):
    p = bytearray()
    for k, t, sub, data in blocks:
        g = stream(k)
        p += struct.pack('<I', k)
        p.append(t ^ next(g))
        if t == 4:
            p += _x(struct.pack('<I', len(data)), g)
        elif t == 5:
            p += _x(struct.pack('<I', len(data) // SZ[sub]), g)
            p.append(sub ^ next(g))
        p += _x(data, g)
    body = pad(bytes(p))
    return body + digest(body)


def _filler():
    """Blocks of every kind, so the tests walk all of them."""
    return [
        (0x11111111, 1, None, b''),
        (0x22222222, 2, None, b''),
        (0x01234567, 5, 3, bytes([0, 1, 2, 1])),
        (0x89ABCDEF, 5, 9, struct.pack('<5H', 1, 2, 3, 4, 5)),
        (0x0BADF00D, 11, None, struct.pack('<Q', 0x1122334455667788)),
        (0x7FFFFFFF, 17, None, struct.pack('<d', 2.5)),
        (0xFFFFFFFF, 12, None, b'\xfe'),
        (0x00000000, 4, None, bytes(range(40))),
        (0x5A5A5A5A, 5, 17, b''),            # an empty array
    ]


def make(game):
    if game == 'swsh':
        misc = bytearray(540); struct.pack_into('<I', misc, 4, 123456); struct.pack_into('<H', misc, 0x11C, 77)
        st = bytearray(272); struct.pack_into('<I', st, 0xD0, 4321)
        b = [(KMISC, 4, None, bytes(misc)), (KMYSTATUS, 4, None, bytes(st))]
    elif game == 'sv':
        b = [(SV_MONEY, 10, None, struct.pack('<I', 2000)), (SV_LP, 10, None, struct.pack('<I', 150)),
             (SV_BBP, 10, None, struct.pack('<I', 30))]
    elif game == 'la':
        b = [(LA_MONEY, 10, None, struct.pack('<I', 3000))]
    else:
        raise ValueError(game)
    f = _filler()
    return encode(f[:4] + b + f[4:])


def values(raw):
    ok, bl = decode(raw)
    d = {k: (t, data) for k, t, sub, data in bl}
    v = {}
    if KMISC in d and d[KMISC][0] == 4:           # Sword and Shield
        if len(d[KMISC][1]) >= 0x11E:
            v['swsh_money'] = struct.unpack_from('<I', d[KMISC][1], 4)[0]
            v['swsh_bp'] = struct.unpack_from('<H', d[KMISC][1], 0x11C)[0]
        if KMYSTATUS in d and d[KMYSTATUS][0] == 4 and len(d[KMYSTATUS][1]) >= 0xD4:
            v['swsh_watts'] = struct.unpack_from('<I', d[KMYSTATUS][1], 0xD0)[0]
        return ok, v, bl
    game = ('sv', (SV_MONEY, SV_LP, SV_BBP)) if d.get(SV_MONEY, (0,))[0] == 10 else \
           ('la', (LA_MONEY,)) if d.get(LA_MONEY, (0,))[0] == 10 else (None, ())
    for k in game[1]:
        if k in d and d[k][0] == 10:
            v['%s_%s' % (game[0], {SV_MONEY: 'money', SV_LP: 'lp', SV_BBP: 'bbp', LA_MONEY: 'money'}[k])] = struct.unpack('<I', d[k][1])[0]
    return ok, v, bl


if __name__ == '__main__':
    assert hashlib.sha256(b'abc').hexdigest().startswith('ba7816bf')
    for g in ('swsh', 'sv', 'la'):
        raw = make(g)
        ok, bl = decode(raw)
        assert ok and encode(bl) == raw, g
    for path in sys.argv[1:]:   # real saves: must decode and encode back byte for byte
        raw = open(path, 'rb').read()
        ok, bl = decode(raw)
        assert ok and encode(bl) == raw, path
    print('swish_ref: ok')
