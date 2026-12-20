"""Checks a profile the app saved after Unlock all: decodes it with the separate Python reference and
compares every value with what Unlock all should give. Usage: check_btd5.py FILE [ORIGINAL]"""
import json
import sys

import btd5_ref as r

raw = open(sys.argv[1], 'rb').read()
plain = r.decode(raw)
got = json.loads(plain.decode('utf-8'))
want = r.unlocked(r.profile())
assert got == want, 'values differ:\n%s\n%s' % (json.dumps(got, sort_keys=True), json.dumps(want, sort_keys=True))
assert r.encode(plain, upper=raw[6:14] != raw[6:14].lower()) == raw, 're-encoding differs'
if len(sys.argv) > 2:
    # Only the changed values may differ: the text around them must be the same.
    before = r.decode(open(sys.argv[2], 'rb').read()).decode('utf-8')
    for key in ('"Name":', '"Version":', '"UnlockAll":false', '"BypassRanks":false', '"Rank":2', '"Enabled":false'):
        assert (key in before) == (key in plain.decode('utf-8')), key
print('btd5 unlocked profile ok')
