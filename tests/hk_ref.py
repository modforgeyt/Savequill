"""Independent reference for Hollow Knight userN.dat, in pure Python (no packages needed).

The PC kind (which 1.4.3.2 also writes on the Switch): a .NET BinaryFormatter string record
(22-byte header, 7-bit length, text, 0x0B) holding base64 of the JSON encrypted with AES-256-ECB
and PKCS#7 padding under the game's fixed key. Older Switch versions wrote the JSON as plain text.
Used to make test saves and to check what the editor wrote."""
import base64, json, sys

KEY = b'UKu52ePUBwetZ9wNX88o54dnfKRu0T1l'
HDR = bytes([0, 1, 0, 0, 0, 255, 255, 255, 255, 1, 0, 0, 0, 0, 0, 0, 0, 6, 1, 0, 0, 0])


def _xt(a): return ((a << 1) ^ 0x1B) & 0xFF if a & 0x80 else a << 1


def _mul(a, b):
    r = 0
    while b:
        if b & 1: r ^= a
        a = _xt(a); b >>= 1
    return r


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
INV = [0] * 256
for _i, _v in enumerate(SBOX): INV[_v] = _i


def _expand256(key):
    w = [list(key[i:i + 4]) for i in range(0, 32, 4)]
    rc = 1
    for i in range(8, 60):
        t = list(w[i - 1])
        if i % 8 == 0:
            t = [SBOX[b] for b in t[1:] + t[:1]]
            t[0] ^= rc
            rc = _xt(rc)
        elif i % 8 == 4:
            t = [SBOX[b] for b in t]
        w.append([a ^ b for a, b in zip(w[i - 8], t)])
    return [sum(w[r * 4:r * 4 + 4], []) for r in range(15)]


RK = _expand256(KEY)


def _mix(s, inv):
    o = []
    m = (14, 11, 13, 9) if inv else (2, 3, 1, 1)
    for c in range(4):
        a = s[4 * c:4 * c + 4]
        o += [_mul(a[0], m[(0 - i) % 4]) ^ _mul(a[1], m[(1 - i) % 4]) ^ _mul(a[2], m[(2 - i) % 4]) ^ _mul(a[3], m[(3 - i) % 4]) for i in range(4)]
    return o


def enc_block(rk, blk):
    s = [a ^ b for a, b in zip(blk, rk[0])]
    for r in range(1, 15):
        s = [SBOX[b] for b in s]
        s = [s[(i + 4 * (i % 4)) % 16] for i in range(16)]
        if r != 14: s = _mix(s, False)
        s = [a ^ b for a, b in zip(s, rk[r])]
    return bytes(s)


def dec_block(rk, blk):
    s = [a ^ b for a, b in zip(blk, rk[14])]
    for r in range(13, -1, -1):
        s = [s[(i - 4 * (i % 4)) % 16] for i in range(16)]
        s = [INV[b] for b in s]
        s = [a ^ b for a, b in zip(s, rk[r])]
        if r != 0: s = _mix(s, True)
    return bytes(s)


def _len7(n):
    o = bytearray()
    while True:
        o.append((n & 0x7F) | (0x80 if n >= 0x80 else 0))
        if n < 0x80: return bytes(o)
        n >>= 7


def wrap(text):
    k = 16 - len(text) % 16
    p = text + bytes([k]) * k
    ct = b''.join(enc_block(RK, p[i:i + 16]) for i in range(0, len(p), 16))
    b = base64.b64encode(ct)
    return HDR + _len7(len(b)) + b + b'\x0b'


def unwrap(data):
    """Returns (json bytes, kind)."""
    if data[:22] != HDR:
        return (data[3:], 'bom') if data[:3] == b'\xef\xbb\xbf' else (data, 'plain')
    p, n, s = 22, 0, 0
    while True:
        c = data[p]; p += 1; n |= (c & 0x7F) << s; s += 7
        if c < 0x80: break
    assert p + n + 1 == len(data) and data[-1] == 0x0B, 'bad record'
    ct = base64.b64decode(data[p:p + n], validate=True)
    pt = b''.join(dec_block(RK, ct[i:i + 16]) for i in range(0, len(ct), 16))
    k = pt[-1]
    assert 1 <= k <= 16 and pt[-k:] == bytes([k]) * k, 'bad padding'
    return pt[:-k], 'enc'


def player():
    p = {'version': '1.4.3.2', 'profileID': 1, 'geo': 1234, 'health': 5, 'maxHealth': 5, 'maxHealthBase': 5,
         'heartPieces': 2, 'MPReserveMax': 33, 'vesselFragments': 0, 'charmSlots': 3, 'nailSmithUpgrades': 0,
         'nailDamage': 5, 'dreamOrbs': 100, 'ore': 1, 'simpleKeys': 0, 'rancidEggs': 2,
         'trinket1': 1, 'trinket2': 0, 'trinket3': 0, 'trinket4': 0,
         'fireballLevel': 1, 'quakeLevel': 0, 'screamLevel': 0, 'hasSpell': True,
         'hasDash': True, 'canDash': True, 'hasShadowDash': False, 'canShadowDash': False,
         'hasWalljump': False, 'canWallJump': False, 'hasDoubleJump': False, 'hasSuperDash': False,
         'canSuperDash': False, 'hasAcidArmour': False, 'hasDreamNail': False, 'dreamNailUpgraded': False,
         'hasDreamGate': False, 'hasNailArt': False, 'hasCyclone': False, 'hasDashSlash': False,
         'hasUpwardSlash': False, 'hasAllNailArts': False, 'hasLantern': False, 'hasKingsBrand': False,
         'hasTramPass': False, 'hasMap': True, 'hasQuill': True, 'hasCharm': True, 'charmsOwned': 2,
         'royalCharmState': 0, 'grimmChildLevel': 0, 'equippedCharms': [2]}
    for i in range(1, 41):
        p['gotCharm_%d' % i] = i <= 2
        p['equippedCharm_%d' % i] = i == 2
    return p


def make(kind):
    d = {'playerData': player(),
         'sceneData': {'geo': 'not this one', 'persistentBoolItems': [{'id': 'say \\"true\\"', 'activated': True}]}}
    if kind == 'enc':
        return wrap(json.dumps(d, separators=(',', ':')).encode())
    text = json.dumps(d, indent=2).replace('\n', '\r\n').encode()
    return b'\xef\xbb\xbf' + text + b'   ' if kind == 'bom' else text


def read(data):
    j, kind = unwrap(data)
    return json.loads(j.decode('utf-8')), kind


if __name__ == '__main__':
    # FIPS-197 C.3 (AES-256)
    rk = _expand256(bytes(range(32)))
    pt = bytes.fromhex('00112233445566778899aabbccddeeff')
    ct = enc_block(rk, pt)
    assert ct.hex() == '8ea2b7ca516745bfeafc49904b496089', ct.hex()
    assert dec_block(rk, ct) == pt
    for k in ('plain', 'bom', 'enc'):
        d, kind = read(make(k))
        assert kind == k and d['playerData']['geo'] == 1234
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
        c = Cipher(algorithms.AES(KEY), modes.ECB()).encryptor()
        m = bytes(range(48))
        assert c.update(m) + c.finalize() == b''.join(enc_block(RK, m[i:i + 16]) for i in range(0, 48, 16))
    except ImportError:
        pass
    print('hk_ref: ok')
