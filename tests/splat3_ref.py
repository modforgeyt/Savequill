"""Reference Splatoon 3 save codec in Python, to cross-check the C code in source/splat3.c.
Written from the format description in Kalamar's s3save.py (github.com/CyriacFR/Kalamar, MIT).
AES comes from the `cryptography` package, not from the app. Also makes made-up test files:
a MessagePack plaintext, and an NSO "main" with the code pattern the app looks for.
No real game data is used: the key table in the tests is invented."""
import os, struct
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

M = 0xFFFFFFFF


def murmur3(data, seed=0):
    if isinstance(data, str):
        data = data.encode()
    c1, c2 = 0xcc9e2d51, 0x1b873593
    rot = lambda x, k: ((x << k) | (x >> (32 - k))) & M
    h = seed & M
    n = len(data) // 4
    for i in range(n):
        k = struct.unpack_from('<I', data, 4 * i)[0]
        k = rot((k * c1) & M, 15) * c2 & M
        h = (rot(h ^ k, 13) * 5 + 0xe6546b64) & M
    tail = data[4 * n:]
    if tail:
        k = int.from_bytes(tail, 'little')
        k = rot((k * c1) & M, 15) * c2 & M
        h ^= k
    h ^= len(data)
    h ^= h >> 16; h = h * 0x85ebca6b & M
    h ^= h >> 13; h = h * 0xc2b2ae35 & M
    return h ^ (h >> 16)


class Rand:
    def __init__(self, seed):
        s = []
        v = seed & M
        for i in range(4):
            v = (0x6C078965 * (v ^ (v >> 30)) + i + 1) & M
            s.append(v)
        self.s = s

    def u32(self):
        x, y, z, w = self.s
        t = (x ^ (x << 11)) & M
        w2 = (w ^ (w >> 19) ^ t ^ (t >> 8)) & M
        self.s = [y, z, w, w2]
        return w2


def derive(table, seed):
    r = Rand(table[Rand(seed).u32() >> 27])
    outs = [r.u32() for _ in range(48)]
    b = bytes(v >> 24 for v in outs)
    return b[:32], b[32:], outs[0]


def ctr(key, counter, data):
    e = Cipher(algorithms.AES(key), modes.CTR(counter)).encryptor()
    return e.update(data) + e.finalize()


def encode(table, seed, plain):
    key, c, first = derive(table, seed)
    body = ctr(key, c, plain)
    return struct.pack('<II', seed, (murmur3(body, seed) + first) & M) + body


def decode(table, data):
    seed, check = struct.unpack_from('<II', data, 0)
    key, c, first = derive(table, seed)
    body = data[8:]
    if (murmur3(body, seed) + first) & M != check:
        raise ValueError('checksum')
    return ctr(key, c, body)


# ---------- MessagePack (enough for the tests) ----------
class U32:
    """An integer written as 0xCE, like the game's hashed keys."""
    def __init__(self, v):
        self.v = v


def pack(v):
    if isinstance(v, U32):
        return b'\xce' + struct.pack('>I', v.v)
    if v is None:
        return b'\xc0'
    if v is True:
        return b'\xc3'
    if v is False:
        return b'\xc2'
    if isinstance(v, float):
        return b'\xca' + struct.pack('>f', v)
    if isinstance(v, int):
        if 0 <= v <= 0x7F or -32 <= v < 0:
            return bytes([v & 0xFF])
        for f, lo, hi, fmt in ((0xCC, 0, 0xFF, '>B'), (0xCD, 0, 0xFFFF, '>H'), (0xCE, 0, M, '>I'),
                               (0xD0, -128, 127, '>b'), (0xD1, -32768, 32767, '>h'), (0xD2, -(1 << 31), (1 << 31) - 1, '>i')):
            if lo <= v <= hi:
                return bytes([f]) + struct.pack(fmt, v)
        return b'\xd3' + struct.pack('>q', v)
    if isinstance(v, bytes):
        return b'\xc4' + bytes([len(v)]) + v
    if isinstance(v, str):
        b = v.encode()
        return (bytes([0xA0 | len(b)]) if len(b) < 32 else b'\xd9' + bytes([len(b)])) + b
    if isinstance(v, list):
        return (bytes([0x90 | len(v)]) if len(v) < 16 else b'\xdc' + struct.pack('>H', len(v))) + b''.join(pack(x) for x in v)
    if isinstance(v, dict):
        out = bytes([0x80 | len(v)]) if len(v) < 16 else b'\xde' + struct.pack('>H', len(v))
        for k, x in v.items():
            out += pack(U32(murmur3(k)) if isinstance(k, str) else k) + pack(x)
        return out
    raise TypeError(type(v))


def plain(roots, version=0x000C0001):
    return b'MS\x00\x04' + struct.pack('>I', version) + b''.join(pack(r) for r in roots)


TEST_TABLE = [(0x9E3779B9 * (i + 1) ^ 0x5A5A1234) & M for i in range(32)]


def sample_roots(money=1234567, shell=12, rank0=41, prlz=250, keys=4, dup_money=False):
    seen = lambda t: {'DateTimeUtc': U32(t), 'IsLookedCustomize': False}
    gear = lambda r, sk: {'Exp': 7, 'TotalExp': 900, 'Rarity': r, 'MainSkill': sk, 'ExSkillArray': [3, -1, -1][:r + 1],
                          'LastPlayDateTimeUtc': U32(1700000000), 'RandomContext': U32(0xDEADBEEF)}
    game = {
        'Customize': {'HaveWeaponMap': {40: seen(1600000000)}, 'HaveGearHeadMap': {i: seen(5) for i in range(18)},
                      'HaveGearClothesMap': {2: seen(5)}, 'HaveGearShoesMap': {3: seen(5)}, 'HaveEmoteMap': {}},
        'Common': {'Coordinates': {'HairId': 3, 'SkinColor': 2}},
        'Sdodr': {'Inventory': {'JemNumInner': prlz, 'CoinLockerKeyNumInner': keys}, 'Flag': True},
        'Plaza': {'OekakiImage': [str(i * 999) for i in range(20)], 'IsOekakiVertical': False},
        'Options': {'Sensitivity': 1.5, 'Offset': -5, 'Big': -200, 'Blob': bytes(range(40)), 'Nothing': None},
    }
    if dup_money:
        game['Money'] = 1
    player = {
        'UserName': 'Tester', 'Identifier': '1234',
        'Money': money, 'Shell': shell, 'PlayerRank': rank0, 'PlayerRankExp': 5000,
        'HaveWeaponMap': {40: {'Level': 3, 'MaxWeaponPower': 1.5, 'Seen': True}, 1010: {'Level': 1}, 7020: {'Level': 10}},
        'HaveGearHeadMap': {i: gear(i % 3, 4) for i in range(18)},
        'HaveGearClothesMap': {2: gear(2, 1)}, 'HaveGearShoesMap': {3: gear(0, 0)},
        'HaveNamePlateBgMap': {1: {'AcquiredDateTimeUtc': U32(555)}},
        'HaveBynameAdjectiveMap': {1: True}, 'HaveBynameSubjectMap': {}, 'HaveEmoteMap': {},
    }
    return [game, player]


# ---------- BYML v7 tables like the game's RSDB/*.rstbl.byml (written from the zeldamods.org format notes) ----------
def byml_v7(rows):
    keys = sorted({k for r in rows for k in r})
    strs = sorted({v for r in rows for v in r.values() if isinstance(v, str)})

    def strtab(lst):
        base = 4 + 4 * (len(lst) + 1)
        offs, data = [], bytearray()
        for x in lst:
            offs.append(base + len(data))
            data += x.encode() + b'\0'
        offs.append(base + len(data))
        out = bytearray([0xC2]) + len(lst).to_bytes(3, 'little') + b''.join(struct.pack('<I', o) for o in offs) + data
        while len(out) % 4:
            out.append(0)
        return out

    kt, st = strtab(keys), strtab(strs)
    ko, so = 16, 16 + len(kt)
    ro = so + len(st)
    n = len(rows)
    root_len = 4 + ((n + 3) & ~3) + 4 * n
    dicts, offs, at = bytearray(), [], ro + root_len
    for r in rows:
        offs.append(at + len(dicts))
        items = sorted(r.items(), key=lambda kv: keys.index(kv[0]))
        dicts += bytes([0xC1]) + len(items).to_bytes(3, 'little')
        for k, v in items:
            if isinstance(v, str):
                dicts += keys.index(k).to_bytes(3, 'little') + b'\xa0' + struct.pack('<I', strs.index(v))
            else:
                dicts += keys.index(k).to_bytes(3, 'little') + b'\xd1' + struct.pack('<i', v)
    root = bytearray([0xC0]) + n.to_bytes(3, 'little') + bytes([0xC1] * n)
    while len(root) % 4:
        root.append(0)
    root += b''.join(struct.pack('<I', o) for o in offs)
    return b'YB' + struct.pack('<HIII', 7, ko, so, ro) + bytes(kt) + bytes(st) + bytes(root) + bytes(dicts)


def gear_row(i, r, sk, how='Shop'):
    return {'Id': i, 'Rarity': r, 'Skill': sk, 'HowToGet': how, '__RowId': 'G%05d' % i, 'Price': 100}


RSDB = {
    'WeaponInfoMain': [{'Id': 40, 'Type': 'Versus'}, {'Id': 1010, 'Type': 'Versus'}, {'Id': 7020, 'Type': 'Versus'},
                       {'Id': 2000, 'Type': 'Versus'}, {'Id': 50, 'Type': 'Versus'}, {'Id': 60, 'Type': 'Coop'},
                       {'Id': 2000, 'Type': 'Versus'}, {'Type': 'Versus'}, {'Id': 300, 'Type': 'Mission'}],
    'GearInfoHead': [gear_row(i, i % 3, 'SquidMove_Up') for i in range(18)] +
                    [gear_row(1000, 1, 'MainInk_Save'), gear_row(3007, 1, 'MainInk_Save'), gear_row(5000, 2, 'MainInk_Save', 'Impossible'),
                     gear_row(21000, 2, 'NotAnAbility')],
    'GearInfoClothes': [gear_row(2, 2, 'SubInk_Save'), gear_row(2000, 2, 'SubInk_Save'), gear_row(1030, 0, 'SubInk_Save')],
    'GearInfoShoes': [gear_row(3, 0, 'MainInk_Save'), gear_row(3000, 0, 'InkRecovery_Up')],
    'NamePlateBgInfo': [{'Id': 1}, {'Id': 2}, {'Id': 3}],
    'BynameAdjectiveInfo': [{'Id': 1}, {'Id': 2}],
    'BynameSubjectInfo': [{'Id': 1}, {'Id': 2}, {'Id': 3}],
    'EmoteInfo': [{'Id': 5}, {'Id': 6}],
}


def write_rsdb(d, tag='c00', zs_tool=None):
    """The tables as RSDB/<Name>.Product.<tag>.rstbl.byml.zs (zstd by zs_tool, a small C helper)."""
    import subprocess
    os.makedirs(d, exist_ok=True)
    for name, rows in RSDB.items():
        raw = os.path.join(d, '%s.Product.%s.rstbl.byml' % (name, tag))
        open(raw, 'wb').write(byml_v7(rows))
        subprocess.run([zs_tool, raw, raw + '.zs'], check=True)
        os.remove(raw)


# ---------- an NSO "main" with the table-lookup code ----------
def lz4_compress(data):
    """Greedy LZ4 block compressor (valid blocks, not a good ratio)."""
    out = bytearray()
    n = len(data)
    i = anchor = 0
    last = {}

    def seq(lit, off, mlen):
        ln = len(lit)
        t = (min(ln, 15) << 4) | (min(mlen - 4, 15) if mlen else 0)
        out.append(t)
        if ln >= 15:
            r = ln - 15
            while r >= 255:
                out.append(255); r -= 255
            out.append(r)
        out.extend(lit)
        if mlen:
            out.extend(struct.pack('<H', off))
            if mlen - 4 >= 15:
                r = mlen - 4 - 15
                while r >= 255:
                    out.append(255); r -= 255
                out.append(r)

    while i + 12 <= n:
        k = bytes(data[i:i + 4])
        j = last.get(k)
        last[k] = i
        if j is not None and i - j <= 0xFFFF:
            m = 4
            while i + m < n - 5 and data[j + m] == data[i + m]:
                m += 1
            seq(data[anchor:i], i - j, m)
            i += m
            anchor = i
        else:
            i += 1
    seq(data[anchor:], 0, 0)
    return bytes(out)


def _adrp(rd, pc, target):
    imm = ((target & ~0xFFF) - (pc & ~0xFFF)) >> 12
    imm &= (1 << 21) - 1
    return 0x90000000 | ((imm & 3) << 29) | ((imm >> 2) << 5) | rd


def lookup_code(pc0, table_addr, with_movk=True):
    """24 words of filler, then the lookup: ..., movk, ..., adrp, add, lsr, ldr. Returns words."""
    NOP = 0xD503201F
    w = [NOP] * 26
    if with_movk:
        w[10] = 0x72AD80E0 | 8                              # movk w8, #0x6c07, lsl #16
    w[21] = _adrp(9, pc0 + 4 * 21, table_addr)             # adrp x9, table@page
    w[22] = 0x91000000 | ((table_addr & 0xFFF) << 10) | (9 << 5) | 9   # add x9, x9, #table@pageoff
    w[23] = NOP
    w[24] = 0x531B7C00 | (10 << 5) | 10                    # lsr w10, w10, #27
    w[25] = 0xB8605800 | (10 << 16) | (9 << 5) | 11         # ldr w11, [x9, w10, uxtw #2]
    return w


ABILITIES = 'None = -1 , MainInk_Save = 0 , SubInk_Save = 1 , InkRecovery_Up = 2 , SquidMove_Up = 4'


def make_nso(table, tables_at=(0x5520,), decoy=True, compress=True, abilities=ABILITIES):
    text = bytearray(os.urandom(0) or bytes((i * 37) & 0xFF for i in range(0x4000)))
    text[0:4] = b'\x00\x00\x00\x00'
    pcs = [0x1000 + 0x200 * k for k in range(len(tables_at))]
    for pc, addr in zip(pcs, tables_at):
        for k, word in enumerate(lookup_code(pc, addr)):
            struct.pack_into('<I', text, pc + 4 * k, word)
    if decoy:  # the same lsr/ldr with no sead::Random initialiser nearby: must be ignored
        for k, word in enumerate(lookup_code(0x3000, 0x5100, with_movk=False)):
            struct.pack_into('<I', text, 0x3000 + 4 * k, word)
    ro = bytearray(bytes((i * 11 + 5) & 0xFF for i in range(0x2000)))
    for addr in tables_at:
        for k, v in enumerate(table):
            struct.pack_into('<I', ro, addr - 0x4000 + 4 * k, v)
    if abilities:
        ro[0x200:0x200 + len(abilities) + 1] = abilities.encode() + b'\0'
    data = bytearray(b'DATA' * 0x100)
    segs = [(bytes(text), 0x0), (bytes(ro), 0x4000), (bytes(data), 0x6000)]
    hdr = bytearray(0x100)
    hdr[0:4] = b'NSO0'
    comp = [lz4_compress(s) if compress else s for s, _ in segs]
    struct.pack_into('<I', hdr, 0xC, 7 if compress else 0)
    off = 0x100
    for k, ((s, mo), c) in enumerate(zip(segs, comp)):
        struct.pack_into('<III', hdr, 0x10 + 0x10 * k, off, mo, len(s))
        struct.pack_into('<I', hdr, 0x60 + 4 * k, len(c))
        off += len(c)
    return bytes(hdr) + b''.join(comp)


def write_table(path, table):
    open(path, 'w').write(''.join('%08x\n' % v for v in table))


if __name__ == '__main__':
    # Self-checks of this reference against published test vectors.
    assert murmur3(b'', 1) == 0x514E28B7 and murmur3(b'', 0xFFFFFFFF) == 0x81F16F39
    assert murmur3(b'Hello, world!', 0x9747B28C) == 0x24884CBA
    assert murmur3(b'aaaa', 0x9747B28C) == 0x5A97808A
    p = plain(sample_roots())
    for seed in (0, 1, 0xDEADBEEF):
        assert decode(TEST_TABLE, encode(TEST_TABLE, seed, p)) == p
    print('splat3_ref ok')
