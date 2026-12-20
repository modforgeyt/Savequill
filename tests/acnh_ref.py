# Reference for Animal Crossing: New Horizons personal.dat, written apart from source/acnh.c so the
# tests check one against the other. Formats are facts from NHSE (github.com/kwsch/NHSE, GPL-3.0).
# Pure Python (AES included), so the tests need nothing installed.
import struct

M = 0xFFFFFFFF

# ---------- AES-128 (FIPS-197), encryption only, enough for CTR mode ----------
def _xt(a): return ((a << 1) ^ 0x1B) & 0xFF if a & 0x80 else a << 1

def _sbox():
    s = [0] * 256
    p = q = 1
    while True:
        p = p ^ ((p << 1) & 0xFF) ^ (0x1B if p & 0x80 else 0)
        q ^= q << 1; q ^= q << 2; q ^= q << 4; q &= 0xFF
        if q & 0x80: q ^= 0x09
        x = q ^ ((q << 1 | q >> 7) & 0xFF) ^ ((q << 2 | q >> 6) & 0xFF) ^ ((q << 3 | q >> 5) & 0xFF) ^ ((q << 4 | q >> 4) & 0xFF)
        s[p] = x ^ 0x63
        if p == 1: break
    s[0] = 0x63
    return s

SBOX = _sbox()

def _expand(key):
    w = [list(key[i:i + 4]) for i in range(0, 16, 4)]
    rc = 1
    for i in range(4, 44):
        t = list(w[i - 1])
        if i % 4 == 0:
            t = [SBOX[b] for b in t[1:] + t[:1]]
            t[0] ^= rc
            rc = _xt(rc)
        w.append([a ^ b for a, b in zip(w[i - 4], t)])
    return [sum(w[r * 4:r * 4 + 4], []) for r in range(11)]

def aes128_block(rk, blk):
    s = [a ^ b for a, b in zip(blk, rk[0])]
    for r in range(1, 11):
        s = [SBOX[b] for b in s]
        s = [s[(i + 4 * (i % 4)) % 16] for i in range(16)]   # shift rows (column-major state)
        if r != 10:
            o = []
            for c in range(4):
                a = s[4 * c:4 * c + 4]
                t = a[0] ^ a[1] ^ a[2] ^ a[3]
                o += [a[i] ^ t ^ _xt(a[i] ^ a[(i + 1) % 4]) for i in range(4)]
            s = o
        s = [a ^ b for a, b in zip(s, rk[r])]
    return bytes(s)

def aes128_ctr(key, ctr, data):
    rk = _expand(key)
    c = int.from_bytes(ctr, 'big')
    out = bytearray(data)
    for off in range(0, len(out), 16):
        ks = aes128_block(rk, list(c.to_bytes(16, 'big')))
        for i in range(min(16, len(out) - off)):
            out[off + i] ^= ks[i]
        c = (c + 1) & ((1 << 128) - 1)
    return bytes(out)

# ---------- key and counter from the header ----------
class Xs:
    def __init__(self, seed):
        a = (0x6C078965 * (seed ^ (seed >> 30)) + 1) & M
        b = (0x6C078965 * (a ^ (a >> 30)) + 2) & M
        c = (0x6C078965 * (b ^ (b >> 30)) + 3) & M
        d = (0x6C078965 * (c ^ (c >> 30)) + 4) & M
        self.s = [a, b, c, d]

    def next(self):
        a, b, c, d = self.s
        t = a ^ ((a << 11) & M)
        t ^= t >> 8
        n = (t ^ d ^ (d >> 19)) & M
        self.s = [b, c, d, n]
        return n

def _param(v, i):
    x = Xs(v[v[i] & 0x7F])
    for _ in range(((v[v[i + 1] & 0x7F] & 0xF) + 1) * 2): x.next()
    return bytes((x.next() >> 24) & 0xFF for _ in range(16))

def crypt(hdr, data):
    v = struct.unpack_from('<128I', hdr, 0x100)
    return aes128_ctr(_param(v, 0), _param(v, 2), data)

def make_header(major, minor, rev, seed):
    x = Xs(seed)
    h = bytearray(0x300)
    struct.pack_into('<IIHHHH', h, 0, major, minor, 2, 0, 2, rev)
    for i in range(128): struct.pack_into('<I', h, 0x100 + 4 * i, x.next())
    return bytes(h)

# ---------- hashes and encrypted numbers ----------
def murmur3(b):
    rot = lambda x, k: ((x << k) | (x >> (32 - k))) & M
    h = 0
    for (k,) in struct.iter_unpack('<I', b):
        k = rot((k * 0xCC9E2D51) & M, 15) * 0x1B873593 & M
        h = (rot(h ^ k, 13) * 5 + 0xE6546B64) & M
    h ^= len(b); h ^= h >> 16; h = h * 0x85EBCA6B & M; h ^= h >> 13; h = h * 0xC2B2AE35 & M; h ^= h >> 16
    return h

def enc_sum(e): return (e + (e >> 16) + (e >> 24) + (e >> 8) - 0x2D) & 0xFF

def enc_get(d, o):
    e, adj, sh, chk = struct.unpack_from('<IHBB', d, o)
    s = (sh + 3) & 31
    return ((((e >> s) | (e << (32 - s))) & M) + 0x80E32B11 - adj) & M, chk == enc_sum(e)

def enc_put(d, o, v, adj, sh):
    a = (v + adj - 0x80E32B11) & M
    s = (sh + 3) & 31
    e = ((a << s) | (a >> (32 - s))) & M
    struct.pack_into('<IHBB', d, o, e, adj, sh, enc_sum(e))

# ---------- layouts (2.0 and 3.0, the ones the fixtures use) ----------
LAYOUTS = {
    '2.0': dict(size=0x6A520, hash=((0x110, 0x3693C), (0x36A50, 0x33ACC)), pid=0x110 + 0xAFA8, life=0x110 + 0xBFE0,
                other=0x36A50, bank=0x24AFC, major=0x80009, minor=0x80085, rev=28),
    '3.0': dict(size=0x74A40, hash=((0x110, 0x37ACC), (0x37BE0, 0x3CE5C)), pid=0x110 + 0xC138, life=0x110 + 0xD170,
                other=0x37BE0, bank=0x2D69C, major=0xA0002, minor=0xA0028, rev=34),
}

def offsets(L):
    return dict(wallet=L['other'] + 0x10 + 2 * (8 * 20 + 0x18), bank=L['other'] + L['bank'],
                miles=L['life'] + 0x5498, miles_total=L['life'] + 0x54A0, recipes=L['other'] + L['bank'] + 0x10)

def fix_hashes(d, L):
    for o, n in L['hash']:
        struct.pack_into('<I', d, o, murmur3(bytes(d[o + 4:o + 4 + n])))

def hashes_ok(d, L):
    return all(struct.unpack_from('<I', d, o)[0] == murmur3(bytes(d[o + 4:o + 4 + n])) for o, n in L['hash'])

def make(ver='2.0', name='Greg', wallet=1234, bank=56789, miles=4321, total=99999, recipes=(0x006, 0x009, 0x1CA)):
    """personalHeader.dat and personal.dat for a made-up player."""
    L = LAYOUTS[ver]
    d = bytearray((i * 7 + 3) & 0xFF for i in range(L['size']))   # stand-in contents
    o = offsets(L)
    nm = name.encode('utf-16-le')[:20]
    d[L['pid'] + 0x20:L['pid'] + 0x34] = nm + bytes(20 - len(nm))
    enc_put(d, o['wallet'], wallet, 0x1234, 5)
    enc_put(d, o['bank'], bank, 0x0042, 17)
    enc_put(d, o['miles'], miles, 0xBEEF, 0)
    enc_put(d, o['miles_total'], total, 0x0001, 28)
    d[o['recipes']:o['recipes'] + 0x400] = bytes(0x400)
    for r in recipes: d[o['recipes'] + (r >> 3)] |= 1 << (r & 7)
    fix_hashes(d, L)
    hdr = make_header(L['major'], L['minor'], L['rev'], 0xC0FFEE)
    return hdr, crypt(hdr, bytes(d))

def read(hdr, enc, ver):
    L = LAYOUTS[ver]
    d = crypt(hdr, enc)
    o = offsets(L)
    vals = {k: enc_get(d, o[k]) for k in ('wallet', 'bank', 'miles', 'miles_total')}
    bits = d[o['recipes']:o['recipes'] + 0x100]
    new = d[o['recipes'] + 0x200:o['recipes'] + 0x300]
    known = {i for i in range(0x800) if bits[i >> 3] >> (i & 7) & 1}
    newset = {i for i in range(0x800) if new[i >> 3] >> (i & 7) & 1}
    return dict(hashes=hashes_ok(d, L), name=d[L['pid'] + 0x20:L['pid'] + 0x34].decode('utf-16-le').rstrip('\0'),
                known=known, new=newset, **vals)

if __name__ == '__main__':
    # FIPS-197 appendix C.1 (AES-128), then CTR against Python's cryptography package where it is installed.
    rk = _expand(bytes(range(16)))
    assert aes128_block(rk, list(bytes.fromhex('00112233445566778899aabbccddeeff'))).hex() == '69c4e0d86a7b0430d8cdb78070b4c55a'
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
        k, c, data = bytes(range(16)), bytes([0xFF] * 15 + [0xFE]), bytes(range(200))
        e = Cipher(algorithms.AES(k), modes.CTR(c)).encryptor()
        assert aes128_ctr(k, c, data) == e.update(data) + e.finalize()
    except ImportError:
        pass
    print('acnh_ref: ok')
