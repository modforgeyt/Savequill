"""Reference Splatoon 2 save codec in Python, written from effective-spoon (GPL-3.0,
github.com/3096/effective-spoon) to cross-check the C port. Uses the `cryptography` package."""
import re, struct, sys, zlib
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.cmac import CMAC

ENC = [0x483B0, 0x483E0, 0x86840, 0x88D90, 0x88D90, 0x88D90, -1, 0x88D90, 0x88D90]
BODY = [0x483A0, 0x483A0, 0x86800, 0x88D50, 0x88D50, 0x88D50, -1, 0x88D50, 0x88D50]
M = 0xFFFFFFFF

def load_tabs(path):
    s = open(path).read()
    t = {}
    for n in ('CRYPT_TAB1', 'CRYPT_TAB3', 'CRYPT_TAB4', 'CRYPT_TAB7'):
        body = re.search(n + r'\[64\] = \{(.*?)\};', s, re.S).group(1)
        t[n] = [int(x, 16) for x in re.findall(r'0x[0-9A-F]{8}', body)]
    return {1: t['CRYPT_TAB1'], 2: t['CRYPT_TAB1'], 3: t['CRYPT_TAB3'], 4: t['CRYPT_TAB4'],
            5: t['CRYPT_TAB4'], 7: t['CRYPT_TAB7'], 8: t['CRYPT_TAB7']}

class Rng:
    def __init__(self, seed=None, state=None):
        if state is not None:
            self.s = list(state)
        else:
            self.s = []
            for i in range(4):
                seed = (0x6C078965 * (seed ^ (seed >> 30)) + i + 1) & M
                self.s.append(seed)
    def u32(self):
        a = (self.s[0] ^ (self.s[0] << 11)) & M
        b = self.s[3]
        c = a ^ (a >> 8) ^ b ^ (b >> 19)
        self.s = self.s[1:] + [c]
        return c
    def u64(self):
        a = self.s[1]; b = (self.s[0] ^ (self.s[0] << 11)) & M; c = self.s[3]
        self.s[0] = self.s[2]; self.s[1] = c
        d = b ^ (b >> 8) ^ c
        e = d ^ (c >> 19)
        aa = (a ^ (a << 11)) & M
        f = aa ^ (aa >> 8) ^ e ^ (d >> 19)
        self.s[2] = e; self.s[3] = f
        return f | (e << 32)

def key(tab, r):
    out = []
    for _ in range(4):
        k = 0
        for _ in range(4):
            idx = r.u32() >> 26
            sh = (r.u32() >> 27) & 0x18
            k = ((k << 8) | ((tab[idx] >> sh) & 0xFF)) & M
        out.append(k)
    return struct.pack('<4I', *out)

def cbc(k, iv, data, enc):
    c = Cipher(algorithms.AES(k), modes.CBC(iv))
    x = c.encryptor() if enc else c.decryptor()
    return x.update(data) + x.finalize()

def blocks(v, total, seed):
    r = Rng(seed)
    mn = total // 16; mx = mn * 2; cur = 0
    sizes, offs = [], []
    while total - cur > mn:
        mx = min(mx, total - cur)
        rnd = r.u32()
        if v == 8:
            bs = (((((mx - mn) & 0xFFFFFFF0) + 1) * rnd >> 32) + (mn & 0xFFFFFFF0)) & 0xFFFFFFF0
        else:
            bs = ((mx - mn + 1) * rnd >> 32) + mn
        sizes.append(bs); offs.append(cur); cur += bs
    if total > cur:
        sizes.append(total - cur); offs.append(cur)
    idx = list(range(len(sizes)))
    rem = len(idx)
    while rem > 1:
        to = rem - 1
        fr = (rem * r.u32()) >> 32
        idx[fr], idx[to] = idx[to], idx[fr]
        rem -= 1
    res, so = [], 0
    for i in idx:
        res.append((sizes[i], offs[i], so)); so += sizes[i]
    return res

def rev(x):
    return int('{:032b}'.format(x)[::-1], 2)

def shuffle(v, tab, body, crc, iv, unshuffle, decoded):
    seed = ((~rev(crc)) & M if decoded else rev(crc)) if v == 8 else crc
    out = bytearray(len(body))
    for size, frm, to in blocks(v, len(body), seed):
        src, dst = (to, frm) if unshuffle else (frm, to)
        chunk = body[src:src + size]
        if v == 8:
            r = Rng(size)
            biv = struct.pack('<QQ', r.u64(), r.u64())
            chunk = cbc(key(tab, r), biv, chunk, not unshuffle)
        out[dst:dst + size] = chunk
    return bytes(out)

def cmac(k, data):
    c = CMAC(algorithms.AES(k)); c.update(data); return c.finalize()

def decode(f, tabs):
    v = struct.unpack_from('<I', f)[0]
    assert len(f) == ENC[v]
    hdr, body, foot = f[:16], f[16:16 + BODY[v]], f[-0x30:]
    iv, seed, mac = foot[:16], struct.unpack('<4I', foot[16:32]), foot[32:]
    crc = struct.unpack_from('<I', f, 8)[0]
    tab = tabs[v]
    if v in (4, 7, 8): body = shuffle(v, tab, body, crc, iv, True, False)
    kr = Rng(state=seed)
    plain = cbc(key(tab, kr), iv, body, False)
    if v in (7, 8): plain = shuffle(v, tab, plain, crc, iv, True, True)
    ok = cmac(key(tab, kr), plain) == mac
    return hdr + plain, ok

def encode(p, rnd, tabs):
    v = struct.unpack_from('<I', p)[0]
    body = p[16:]
    hdr = bytearray(p[:16]); struct.pack_into('<I', hdr, 8, zlib.crc32(body) & M)
    crc = struct.unpack_from('<I', hdr, 8)[0]
    iv, seed = rnd[:16], struct.unpack('<4I', rnd[16:32])
    tab = tabs[v]
    kr = Rng(state=seed)
    b = shuffle(v, tab, body, crc, iv, False, True) if v in (7, 8) else body
    enc = cbc(key(tab, kr), iv, b, True)
    if v in (4, 7, 8): enc = shuffle(v, tab, enc, crc, iv, False, False)
    return bytes(hdr) + enc + rnd[:32] + cmac(key(tab, kr), body)

if __name__ == '__main__':
    # splat2_ref.py splat2.c encode|decode in out [rnd_hex]
    tabs = load_tabs(sys.argv[1])
    data = open(sys.argv[3], 'rb').read()
    if sys.argv[2] == 'encode':
        open(sys.argv[4], 'wb').write(encode(data, bytes.fromhex(sys.argv[5]), tabs))
    else:
        out, ok = decode(data, tabs)
        open(sys.argv[4], 'wb').write(out)
        sys.exit(0 if ok else 3)
