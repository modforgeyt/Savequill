# Checks Animal Crossing files written by the unit tests against tests/acnh_ref.py (independent code).
# Usage: python3 check_acnh.py DIR   (DIR holds acnh20.bin, acnh30.bin and the acnh_*.dat outputs)
import os, sys
import acnh_ref as a

d = sys.argv[1]
for ver, tag in (('2.0', '20'), ('3.0', '30')):
    raw = open(os.path.join(d, 'acnh%s.bin' % tag), 'rb').read()
    hdr, orig = raw[:0x300], raw[0x300:]
    before = a.read(hdr, orig, ver)
    ed = open(os.path.join(d, 'acnh_edited%s.dat' % tag), 'rb').read()
    r = a.read(hdr, ed, ver)
    assert r['hashes'], ver + ': edited hashes'
    assert r['wallet'] == (54321, True) and r['bank'] == (56789, True) and r['miles'] == (4321, True), ver + ': values %r' % r
    assert r['known'] == (before['known'] - {0x006}) | {0x00A}, ver + ': recipes'
    assert 0x00A in r['new'] and 0x006 not in r['new'], ver + ': new marks'
    # Only the wallet (8 bytes), two recipe bytes, two "new" bytes and the two hashes may differ.
    pd, ed_d = a.crypt(hdr, orig), a.crypt(hdr, ed)
    diff = [i for i in range(len(pd)) if pd[i] != ed_d[i]]
    assert len(diff) <= 8 + 4 + 8, ver + ': %d bytes changed' % len(diff)
    un = a.read(hdr, open(os.path.join(d, 'acnh_unlocked%s.dat' % tag), 'rb').read(), ver)
    assert un['hashes'] and un['wallet'] == (99999, True) and un['bank'] == (999999999, True), ver + ': unlocked %r' % un
    assert un['miles'] == (9999999, True) and un['miles_total'] == (99999, True), ver + ': unlocked miles'
    # Construction kits are left as they were: the fixture knows the bridge kit (0x1CA), not the campsite kit.
    assert 0x1CA in un['known'] and 0x1CD not in un['known'], ver + ': construction kits left alone'
    assert len(un['known']) == 923, ver + ': %d recipes known' % len(un['known'])   # 922 listed, plus the bridge kit
print('acnh checks: ok')
