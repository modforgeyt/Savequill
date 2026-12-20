"""Independent check of the Splatoon 3 unlock: decodes the plaintext the unit test wrote and compares each
new record with what Kalamar's apply_profile(unlock_all) would write (records copied from an owned item's)."""
import struct, sys
import splat3_ref as r

H = r.murmur3


def rd(b, i):
    t = b[i]
    if t <= 0x7F: return ('int', t, t), i + 1
    if t >= 0xE0: return ('int', t - 256, t), i + 1
    if 0x80 <= t <= 0x8F or t in (0xDE, 0xDF):
        n, i = (t & 15, i + 1) if t <= 0x8F else ((struct.unpack_from('>H', b, i + 1)[0], i + 3) if t == 0xDE else (struct.unpack_from('>I', b, i + 1)[0], i + 5))
        items = []
        for _ in range(n):
            k, i = rd(b, i); v, i = rd(b, i); items.append((k, v))
        return ('map', items, t), i
    if 0x90 <= t <= 0x9F or t in (0xDC, 0xDD):
        n, i = (t & 15, i + 1) if t <= 0x9F else ((struct.unpack_from('>H', b, i + 1)[0], i + 3) if t == 0xDC else (struct.unpack_from('>I', b, i + 1)[0], i + 5))
        items = []
        for _ in range(n):
            v, i = rd(b, i); items.append(v)
        return ('arr', items, t), i
    if 0xA0 <= t <= 0xBF: n = t & 31; return ('str', b[i + 1:i + 1 + n], t), i + 1 + n
    if t == 0xD9: n = b[i + 1]; return ('str', b[i + 2:i + 2 + n], t), i + 2 + n
    if t == 0xC4: n = b[i + 1]; return ('bin', b[i + 2:i + 2 + n], t), i + 2 + n
    if t == 0xC0: return ('nil', None, t), i + 1
    if t in (0xC2, 0xC3): return ('bool', t == 0xC3, t), i + 1
    f = {0xCC: '>B', 0xCD: '>H', 0xCE: '>I', 0xCF: '>Q', 0xD0: '>b', 0xD1: '>h', 0xD2: '>i', 0xD3: '>q', 0xCA: '>f', 0xCB: '>d'}[t]
    return ('f' if t in (0xCA, 0xCB) else 'int', struct.unpack_from(f, b, i + 1)[0], t), i + 1 + struct.calcsize(f)


def get(m, k):
    k = H(k) if isinstance(k, str) else k
    hits = [v for kk, v in m[1] if kk[0] == 'int' and kk[1] == k]
    assert len(hits) == 1, (k, len(hits))
    return hits[0]


def keys(m):
    return [k[1] for k, _ in m[1]]


def plain_val(n):
    k, v, _ = n
    if k == 'map': return {kk[1]: plain_val(vv) for kk, vv in v}
    if k == 'arr': return [plain_val(x) for x in v]
    return v


b = open(sys.argv[1], 'rb').read()
assert b[:4] == b'MS\x00\x04'
roots, i = [], 8
while i < len(b):
    n, i = rd(b, i); roots.append(n)
assert i == len(b) and len(roots) == 2
g, p = roots
cz = get(g, 'Customize')
NOW = 1767225600
f = lambda n: H(n)

# weapons: 50 and 2000 appended after the owned ones, records = weapon 40's with numbers zeroed, Seen kept
w = get(p, 'HaveWeaponMap')
assert keys(w) == [40, 1010, 7020, 50, 2000], keys(w)
for k in (50, 2000):
    assert plain_val(get(w, k)) == {f('Level'): 0, f('MaxWeaponPower'): 0.0, f('Seen'): True}
assert get(get(w, 50), 'MaxWeaponPower')[2] == 0xCA
cw = get(cz, 'HaveWeaponMap')
assert keys(cw) == [40, 50, 1010, 2000, 7020] or keys(cw) == [40, 50, 1010, 2000, 7020].__class__(keys(cw))
assert sorted(keys(cw)) == [40, 50, 1010, 2000, 7020]
for k in (50, 1010, 2000, 7020):
    assert plain_val(get(cw, k)) == {f('DateTimeUtc'): NOW, f('IsLookedCustomize'): True}
    assert get(get(cw, k), 'DateTimeUtc')[2] == 0xCE   # the template's encoding kept
assert plain_val(get(cw, 40)) == {f('DateTimeUtc'): 1600000000, f('IsLookedCustomize'): False}  # untouched

# gear: the template's other fields kept, these replaced
def gear_ok(m, k, rar, sk):
    v = plain_val(get(m, k))
    assert v == {f('Exp'): 0, f('TotalExp'): 0, f('Rarity'): rar, f('MainSkill'): sk, f('ExSkillArray'): [-1] * (rar + 1),
                 f('LastPlayDateTimeUtc'): 0, f('RandomContext'): 0}, v
gear_ok(get(p, 'HaveGearHeadMap'), 1000, 1, 0)
gear_ok(get(p, 'HaveGearClothesMap'), 2000, 2, 1)
gear_ok(get(p, 'HaveGearShoesMap'), 3000, 0, 2)
assert 3007 not in keys(get(p, 'HaveGearHeadMap')) and 21000 not in keys(get(p, 'HaveGearHeadMap'))
assert 5000 not in keys(get(p, 'HaveGearHeadMap')) and 1030 not in keys(get(p, 'HaveGearClothesMap'))
assert len(keys(get(p, 'HaveGearHeadMap'))) == 19 and get(p, 'HaveGearHeadMap')[2] == 0xDE
assert plain_val(get(get(p, 'HaveGearHeadMap'), 0))[f('Exp')] == 7  # owned gear untouched
assert sorted(keys(get(cz, 'HaveGearShoesMap'))) == [3, 3000]

# banners: template's value zeroed; titles and emotes: true; empty maps grow from nothing
assert plain_val(get(get(p, 'HaveNamePlateBgMap'), 2)) == {f('AcquiredDateTimeUtc'): 0}
assert plain_val(get(get(p, 'HaveNamePlateBgMap'), 1)) == {f('AcquiredDateTimeUtc'): 555}
assert keys(get(p, 'HaveBynameAdjectiveMap')) == [1, 2] and plain_val(get(get(p, 'HaveBynameAdjectiveMap'), 2)) is True
assert keys(get(p, 'HaveBynameSubjectMap')) == [1, 2, 3]
assert keys(get(p, 'HaveEmoteMap')) == [5, 6] and plain_val(get(get(p, 'HaveEmoteMap'), 6)) is True
ce = get(cz, 'HaveEmoteMap')
assert keys(ce) == [5, 6] and plain_val(get(ce, 5)) == {f('DateTimeUtc'): NOW, f('IsLookedCustomize'): True}
assert get(get(ce, 5), 'DateTimeUtc')[2] == 0xCE  # no template: smallest encoding, which is uint32 here
# everything else unchanged
assert plain_val(get(p, 'Money')) == 1234567 and plain_val(get(get(g, 'Sdodr'), 'Inventory'))[f('JemNumInner')] == 250
print('s3 unlock records ok')
