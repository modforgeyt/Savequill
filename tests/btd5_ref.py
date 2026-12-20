"""Bloons TD 5 DGDATA reference for the tests, written apart from source/btd5.c.

The checksum is a line-by-line port of BloonsCrypt's C# Checksum (github.com/hayleyxyz/BloonsCrypt),
with C# int semantics, and a second port of DgUtil.nk_crc32 from github.com/redwireplatinum/BTDSaveEditor
(C# long semantics). net_random_bytes is .NET's seeded Random (the legacy Knuth generator), so that
BloonsCrypt's own test vector can be checked: Random(0x11223344).NextBytes(0x5000) -> 0x15f33004.
"""
import json

MAGIC = b'DGDATA'


def _s32(x):
    x &= 0xffffffff
    return x - (1 << 32) if x >> 31 else x


def crc_bloonscrypt(data):
    crc = 0
    for b in data:
        crc ^= b
        edx = crc >> 8
        eax = crc & 0xff
        for _ in range(8):
            if eax & 1:
                eax = (_s32(eax) >> 1) & 0xffffffff
                eax = (_s32(eax) ^ _s32(0xEDB88320)) & 0xffffffff
            else:
                eax = (_s32(eax) >> 1) & 0xffffffff
        crc = eax ^ edx
    return crc & 0xffffffff


def crc_dgutil(data):
    poly = 0xdb710641 - (1 << 32)  # (int)0xdb710641, widened to long
    crc = 0
    for b in data:
        v = (b ^ crc) & 0xff
        for _ in range(8):
            if v & 1:
                v ^= poly
            v >>= 1
        crc = ((crc >> 8) & 0xffffff) ^ v
    return crc & 0xffffffff


def net_random_bytes(seed, n):
    MBIG, MSEED = 2147483647, 161803398
    sa = [0] * 56
    mj = MSEED - (MBIG if seed == -2**31 else abs(seed))
    sa[55] = mj
    mk = 1
    for i in range(1, 55):
        ii = (21 * i) % 55
        sa[ii] = mk
        mk = mj - mk
        if mk < 0:
            mk += MBIG
        mj = sa[ii]
    for _ in range(4):
        for i in range(1, 56):
            sa[i] -= sa[1 + (i + 30) % 55]
            if sa[i] < 0:
                sa[i] += MBIG
    a, b = 0, 21
    out = bytearray()
    for _ in range(n):
        a = 1 if a + 1 >= 56 else a + 1
        b = 1 if b + 1 >= 56 else b + 1
        r = sa[a] - sa[b]
        if r == MBIG:
            r -= 1
        if r < 0:
            r += MBIG
        sa[a] = r
        out.append(r & 0xff)
    return bytes(out)


def encode(plain, upper=False):
    crc = crc_bloonscrypt(plain)
    assert crc == crc_dgutil(plain)
    hexs = ('%08X' if upper else '%08x') % crc
    return MAGIC + hexs.encode() + bytes((c + 0x15 + i % 6) & 0xff for i, c in enumerate(plain))


def decode(raw):
    assert raw[:6] == MAGIC, 'no DGDATA magic'
    stored = int(raw[6:14].decode(), 16)
    plain = bytes((c - 0x15 - i % 6) & 0xff for i, c in enumerate(raw[14:]))
    assert crc_bloonscrypt(plain) == stored, 'checksum mismatch'
    return plain


def profile():
    """A profile with the values btd5_nx's save tool documents, plus things the editor must not touch."""
    return {
        "Version": {"LastGame": [4, 7, 0], "link": "", "skuID": ""},
        "Items": {"MonkeyMoney": 150, "Tokens": 3, "MusicOn": True, "SFXOn": False,
                  "PremiumUpgrades": [], "SpecialItems": 0},
        "Levels": {"Rank": 2, "RankXP": 50, "Towers": [
            {"Type": "DartMonkey", "XP": 50, "Note": "x"},
            {"Type": "TackTower", "XP": 0},
            {"Type": "Bloonchipper", "XP": 12},
            {"Type": "Odd\"Name", "XP": 7},
            {"Type": "SniperMonkey", "XP": 1.5},
        ]},
        "UnlockedTowers": [True, True, False, False],
        "UnlockedTowerLevelUps": {
            "DartMonkey": {"PathA": [True, False, False, False], "PathB": [False, False, False, False]},
            "TestTower": {"PathA": [False], "PathB": [False]},
            "TackTower": {"PathA": [False, False, False, False], "PathB": [True, False, False, False]},
        },
        "UnlockedLevel4Upgrades": [False, True, False],
        "SandboxUnlocked": False,
        "FastTrackUnlocked": False,
        "UnlockAll": False,
        "BypassRanks": False,
        "Mastery": {"UnlockedLevel": 0, "Enabled": False},
        "Name": "Grég \"quoted\" \\ name",
    }


def unlocked(p):
    """What Unlock all must turn profile() into."""
    q = json.loads(json.dumps(p))
    q["Items"]["MonkeyMoney"] = 9999999
    q["Items"]["Tokens"] = 99999
    q["Mastery"]["UnlockedLevel"] = 5
    for t in q["Levels"]["Towers"]:
        if t["Type"] in ("DartMonkey", "TackTower", "Bloonchipper"):
            t["XP"] = 1000000
    q["UnlockedTowers"] = [True] * len(q["UnlockedTowers"])
    q["UnlockedLevel4Upgrades"] = [True] * len(q["UnlockedLevel4Upgrades"])
    for name, paths in q["UnlockedTowerLevelUps"].items():
        if name != "TestTower":
            for k in paths:
                paths[k] = [True] * len(paths[k])
    q["SandboxUnlocked"] = True
    q["FastTrackUnlocked"] = True
    return q


def profile_bytes(indent=None):
    text = json.dumps(profile(), indent=indent, ensure_ascii=False, separators=(',', ':') if indent is None else None)
    return text.encode('utf-8')


if __name__ == '__main__':
    d = net_random_bytes(0x11223344, 0x5000)
    assert crc_bloonscrypt(d) == 0x15f33004 == crc_dgutil(d), 'BloonsCrypt test vector'
    p = profile_bytes()
    assert decode(encode(p)) == p
    print('btd5 reference ok')
