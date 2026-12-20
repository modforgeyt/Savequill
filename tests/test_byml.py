# Checks the app's BYML reader/writer against the reference Python one (zeldamods byml-v2).
# Usage: PYTHONPATH=<byml-v2 and sortedcontainers> python3 test_byml.py /tmp/sse-host/byml_tool
import math, os, random, subprocess, sys, tempfile
import byml
from byml import Int, UInt, Float, Int64, UInt64, Double

tool = sys.argv[1]
random.seed(7)

def rand_value(depth):
    r = random.random()
    if depth < 4 and r < 0.15:
        return {f"k{random.randrange(60)}_{i}": rand_value(depth + 1) for i in range(random.randrange(0, 8))}
    if depth < 4 and r < 0.3:
        return [rand_value(depth + 1) for _ in range(random.randrange(0, 9))]
    t = random.randrange(9)
    if t == 0: return Int(random.randrange(-2**31, 2**31))
    if t == 1: return UInt(random.randrange(0, 2**32))
    if t == 2: return Float(struct_float(random.uniform(-1e6, 1e6)))
    if t == 3: return Int64(random.randrange(-2**63, 2**63))
    if t == 4: return UInt64(random.randrange(0, 2**64))
    if t == 5: return Double(random.uniform(-1e300, 1e300))
    if t == 6: return random.random() < 0.5
    if t == 7: return random.choice(["", "Mario", "MarioAloha", "日本語", "x" * 300, "a b"])
    return None

import struct
def struct_float(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]

def same(a, b):
    if type(a) is not type(b) and not (isinstance(a, bool) and isinstance(b, bool)):
        return False
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(same(a[k], b[k]) for k in a)
    if isinstance(a, list):
        return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    if isinstance(a, float) and math.isnan(a):
        return math.isnan(b)
    return a == b

fails = 0
with tempfile.TemporaryDirectory() as d:
    for i in range(300):
        root = rand_value(0)
        if not isinstance(root, (dict, list)):
            root = {"v": root}
        be = i % 2 == 1
        ver = 2 if i % 3 == 0 else 3
        if ver == 2:  # v2 has no 64-bit types or null
            def strip(v):
                if isinstance(v, dict): return {k: strip(x) for k, x in v.items()}
                if isinstance(v, list): return [strip(x) for x in v]
                if isinstance(v, (Int64, UInt64, Double)) or v is None: return Int(1)
                return v
            root = strip(root)
        src = byml.Writer(root, be=be, version=ver).get_bytes()
        a, b = os.path.join(d, "a"), os.path.join(d, "b")
        open(a, "wb").write(src)
        r = subprocess.run([tool, "rt", a, b], capture_output=True, text=True)
        if r.returncode != 0:
            print("tool failed:", r.stderr); fails += 1; continue
        out = open(b, "rb").read()
        if out[:4] != src[:4]:
            print("header changed", i); fails += 1; continue
        if not same(byml.Byml(src).parse(), byml.Byml(out).parse()):
            print("content differs", i); fails += 1; continue
        # writing again must give the same bytes
        r = subprocess.run([tool, "rt", b, a], capture_output=True)
        if open(a, "rb").read() != out:
            print("not stable", i); fails += 1
print("byml round trips:", "FAILED %d" % fails if fails else "all 300 passed")
sys.exit(1 if fails else 0)
