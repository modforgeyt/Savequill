"""Checks what the unit tests' Pokemon edits wrote, with swish_ref (independent of the C code):
the hash is right, every block is as it was except the edited values, and those are as asked."""
import os, sys
import swish_ref as sw

d = sys.argv[1]
EXPECT = {
    0: ('swsh', {'swsh_money': 765432, 'swsh_bp': 1234}, {'swsh_money': 9999999, 'swsh_bp': 9999, 'swsh_watts': 9999999}),
    1: ('sv', {'sv_money': 765432, 'sv_lp': 98765}, {'sv_money': 9999999}),
    2: ('la', {'la_money': 765432}, {'la_money': 9999999}),
}
for k, (g, edit, unlock) in EXPECT.items():
    orig = sw.make(g)
    _, v0, b0 = sw.values(orig)
    for name, want in (('pk_edited_%d.main' % k, edit), ('pk_unlocked_%d.main' % k, dict(edit, **unlock))):
        raw = open(os.path.join(d, name), 'rb').read()
        ok, v, b = sw.values(raw)
        assert ok, name + ': bad hash'
        assert len(raw) == len(orig) and len(b) == len(b0), name
        assert [x[:3] for x in b] == [x[:3] for x in b0], name + ': block layout changed'
        exp = dict(v0, **want)
        assert v == exp, (name, v, exp)
        # only the blocks that hold edited values may differ
        keys = {sw.KMISC, sw.KMYSTATUS, sw.SV_MONEY, sw.SV_LP, sw.SV_BBP, sw.LA_MONEY}
        for x, y in zip(b0, b):
            assert x == y or x[0] in keys, (name, hex(x[0]))
print('pkmn checks ok')
