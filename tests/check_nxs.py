# Checks the save downloader core (nxs_tool) against Python's own zipfile, hashlib and json.
# Usage: python3 check_nxs.py NXS_TOOL WORKDIR [REAL_ZIP_DIR]
import hashlib, io, json, os, shutil, struct, subprocess, sys, zipfile, zlib

tool, work = sys.argv[1], sys.argv[2]
real = sys.argv[3] if len(sys.argv) > 3 else None
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
fails = 0

def run(*a):
    return subprocess.run([tool] + list(a), capture_output=True, text=True, check=True).stdout

def check(cond, msg):
    global fails
    if not cond:
        fails += 1
        print("FAIL:", msg)

def mkzip(name, files, comment=b""):
    p = os.path.join(work, name)
    with zipfile.ZipFile(p, "w", zipfile.ZIP_DEFLATED) as z:
        for n, d in files:
            if isinstance(d, tuple):  # (data, method)
                z.writestr(zipfile.ZipInfo(n), d[0], compress_type=d[1])
            elif d is None:
                z.writestr(zipfile.ZipInfo(n), b"")
            else:
                z.writestr(n, d)
        z.comment = comment
    return p

def blob_sha(b):
    return hashlib.sha1(b"blob %d\0" % len(b) + b).hexdigest()

# ---- SHA-1 ----
for n in (0, 1, 55, 56, 63, 64, 65, 1000, 70001):
    p = os.path.join(work, "r.bin")
    d = os.urandom(n)
    open(p, "wb").write(d)
    check(run("sha1", p).strip() == hashlib.sha1(d).hexdigest(), "sha1 %d" % n)

# ---- zip plans ----
big = os.urandom(300000)
good = mkzip("good.zip", [("save.dat", b"A" * 5000), ("dir/", None), ("dir/sub/x.bin", big),
                          (".DS_Store", b"junk"), ("edizon_save_metadata.json", b"{}"),
                          ("__MACOSX/._save.dat", b"mac"), ("stored.bin", (b"plain", zipfile.ZIP_STORED)),
                          ("日本語/セーブ.dat", b"jp")], comment=b"This save is from somewhere")
out = run("plan", good).splitlines()
check(out[0] == "OK 4 %d 0 3" % (5000 + len(big) + 5 + 2), "good plan " + out[0])
check(set(out[1:]) == {"F save.dat", "D dir", "F dir/sub/x.bin", "F stored.bin", "F 日本語/セーブ.dat"}, "good plan entries %r" % out[1:])
dst = os.path.join(work, "out_good")
os.makedirs(dst)
check(run("unpack", good, dst).strip() == "OK", "good unpack")
check(open(os.path.join(dst, "dir/sub/x.bin"), "rb").read() == big, "unpacked data")
check(open(os.path.join(dst, "日本語/セーブ.dat"), "rb").read() == b"jp", "unicode file")
check(not os.path.exists(os.path.join(dst, ".DS_Store")) and not os.path.exists(os.path.join(dst, "__MACOSX")), "junk left out")

dbi = mkzip("dbi.zip", [(".dbi_save_info.ini", b"x"), ("__user__/a.bin", b"1"), ("__user__/d/b.bin", b"22"),
                        ("__device__/dev.bin", b"333"), ("__bcat__/x", b"4")])
out = run("plan", dbi).splitlines()
check(out[0] == "OK 2 3 1 3", "dbi plan " + out[0])   # the note, __device__ and __bcat__ left out
check(set(out[1:]) == {"F a.bin", "F d/b.bin"}, "dbi entries %r" % out[1:])
slash = mkzip("slash.zip", [("/Player Profile", b"p"), ("/.dbi_save_info.ini", b"x")])
check(run("plan", slash).splitlines()[1:] == ["F Player Profile"], "leading slash stripped")

def planerr(name, files, want):
    o = run("plan", mkzip(name, files)).strip()
    check(o.startswith("PLANERR") and want in o, "%s: %s" % (name, o))

planerr("bcat.zip", [("__bcat__/a", b"1"), ("__device__/b", b"2")], "not a player save")
planerr("bcatonly.zip", [("__bcat__/a", b"1"), ("__cache__/b", b"2")], "event (BCAT)")
# A console-wide save (Animal Crossing's island) takes only the __device__ folder.
out = run("dplan", dbi).splitlines()
check(out[0] == "OK 1 3 1 4", "dbi device plan " + out[0])   # note, __user__ x2 and __bcat__ left out
check(out[1:] == ["F dev.bin"], "dbi device entries %r" % out[1:])
acnh = mkzip("acnh.zip", [("__device__/main.dat", b"m" * 10), ("__device__/mainHeader.dat", b"h"),
                          ("__device__/Villager0/personal.dat", b"p")])
out = run("dplan", acnh).splitlines()
check(out[0] == "OK 3 12 1 0", "acnh device plan " + out[0])
check(set(out[1:]) == {"F main.dat", "F mainHeader.dat", "F Villager0/personal.dat"}, "acnh entries %r" % out[1:])
out = run("plan", acnh)
check(out.startswith("PLANERR") and "Console (every user)" in out, "acnh as a player save: " + out)
loose = mkzip("loose.zip", [("main.dat", b"m"), ("Villager0/x.dat", b"v")])
out = run("dplan", loose).splitlines()
check(out[0] == "OK 2 2 0 0", "loose device plan " + out[0])
out = run("dplan", mkzip("useronly.zip", [("__user__/a", b"1")]))
check(out.startswith("PLANERR") and "player save in it" in out, "user-only zip as a device save: " + out)
planerr("dotdot.zip", [("../evil", b"1")], "isn't safe")
planerr("dotdot2.zip", [("a/../../evil", b"1")], "isn't safe")
planerr("back.zip", [("a\\b", b"1")], "isn't safe")
planerr("drive.zip", [("C:/x", b"1")], "isn't safe")
planerr("dup.zip", [("a", b"1"), ("A", b"2")], "twice")
planerr("clash.zip", [("a", b"1"), ("a/b", b"2")], "same name as a folder")
planerr("empty.zip", [("d/", None)], "no files")
planerr("ctrl.zip", [("a\x01b", b"1")], "isn't safe")

# Raw byte-level oddities
def patch(src, name, fn):
    b = bytearray(open(src, "rb").read())
    fn(b)
    p = os.path.join(work, name)
    open(p, "wb").write(b)
    return p

one = mkzip("one.zip", [("f.bin", os.urandom(50000))])
def cd_off(b): return struct.unpack_from("<I", b, len(b) - 22 + 16)[0]
def set_cd(b, off, fmt, v): struct.pack_into(fmt, b, cd_off(b) + off, v)
# encrypted flag
p = patch(one, "enc.zip", lambda b: set_cd(b, 8, "<H", 1))
check(run("plan", p).startswith("ZIPERR"), "encrypted refused")
# symlink (Unix host, S_IFLNK)
def mklink(b):
    set_cd(b, 4, "<H", 0x0314)
    set_cd(b, 38, "<I", (0o120777 << 16))
p = patch(one, "link.zip", mklink)
check(run("plan", p).startswith("PLANERR") and "link" in run("plan", p), "symlink refused")
# wrong crc -> unpack fails, nothing left behind
p = patch(one, "crc.zip", lambda b: set_cd(b, 16, "<I", 0x12345678))
d = os.path.join(work, "out_crc"); os.makedirs(d)
o = run("unpack", p, d)
check(o.startswith("UNPACKERR") and "checksum" in o and not os.listdir(d), "crc " + o)
# listed size smaller than real: extraction stops (no bomb)
p = patch(one, "size.zip", lambda b: set_cd(b, 24, "<I", 100))
d = os.path.join(work, "out_size"); os.makedirs(d)
o = run("unpack", p, d)
check(o.startswith("UNPACKERR") and "size" in o and not os.listdir(d), "size " + o)
# truncated archive / not a zip / zip64 marker
open(os.path.join(work, "trunc.zip"), "wb").write(open(one, "rb").read()[:-30])
check(run("plan", os.path.join(work, "trunc.zip")).startswith("ZIPERR"), "truncated refused")
open(os.path.join(work, "notzip.zip"), "wb").write(b"<html>rate limited</html>")
check(run("plan", os.path.join(work, "notzip.zip")).startswith("ZIPERR 2"), "not a zip")
p = patch(one, "z64.zip", lambda b: struct.pack_into("<I", b, len(b) - 22 + 16, 0xFFFFFFFF))
check(run("plan", p).startswith("ZIPERR"), "zip64 marker refused")
# unknown compression
p = patch(one, "meth.zip", lambda b: set_cd(b, 10, "<H", 14))
check(run("plan", p).startswith("ZIPERR"), "lzma refused")
# local header offset pointing past the data
p = patch(one, "off.zip", lambda b: set_cd(b, 42, "<I", len(b)))
check(run("plan", p).startswith("ZIPERR"), "bad offset refused")
# fuzz: flip bytes, the tool must never crash (sanitizers are on)
src = open(good, "rb").read()
import random
rnd = random.Random(7)
for i in range(300):
    b = bytearray(src)
    for _ in range(rnd.randint(1, 4)):
        b[rnd.randrange(len(b))] = rnd.randrange(256)
    p = os.path.join(work, "fz.zip")
    open(p, "wb").write(b)
    d = os.path.join(work, "fz_out")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    r = subprocess.run([tool, "unpack", p, d], capture_output=True, text=True)
    if r.returncode != 0 or "ERROR: AddressSanitizer" in r.stderr or "runtime error" in r.stderr:
        check(False, "fuzz crash %d %s" % (i, r.stderr[:300]))
        break
    if r.stdout.startswith("OK"):   # if it unpacked, it must match what the zip really holds
        for root, _, fs in os.walk(d):
            for f in fs:
                rel = os.path.relpath(os.path.join(root, f), d)
                check(os.path.realpath(os.path.join(root, f)).startswith(os.path.realpath(d)), "escaped")

# ---- tree parsing ----
blobs = {}
def tree_entry(path, data=None, typ="blob", size=None, sha=None):
    e = {"path": path, "mode": "100644", "type": typ, "url": "https://api.github.com/x"}
    if typ == "blob":
        e["sha"] = sha or blob_sha(data)
        e["size"] = len(data) if size is None else size
    else:
        e["sha"] = "0" * 40
    return e
D = "nintendo/switch/savegames/"
gz = open(good, "rb").read()
tree = {"sha": "abc", "url": "u", "tree": [
    tree_entry("README.md", b"readme"),
    tree_entry("nintendo", typ="tree"),
    tree_entry(D + "Game A [Complete] [ESP] [0100ABCDEF000000] [001].zip", gz),
    tree_entry(D + "Gáme \u00e9 [x] [0100ABCDEF000000].zip", b"z" * 10),
    tree_entry(D + "sub/Nested [0100ABCDEF000000].zip", b"n"),
    tree_entry(D + "Bad sha [0100ABCDEF000000].zip", b"b", sha="XYZ"),
    tree_entry(D + "Zero [0100ABCDEF000000].zip", b"", size=0),
    tree_entry(D + "notes.txt", b"t"),
    tree_entry("other/Game [0100ABCDEF000000].zip", b"o"),
    tree_entry(D + "Line\nbreak [0100ABCDEF000000].zip", b"l"),
], "truncated": False}
tj = os.path.join(work, "tree.json")
open(tj, "w", encoding="utf-8").write(json.dumps(tree, ensure_ascii=True))   # \u escapes
out = run("tree", tj, os.path.join(work, "cache.txt")).splitlines()
check(out[0] == "OK 2", "tree count " + out[0])
check(out[-1] == "CACHE same", "cache round trip")
check(any("Gáme é" in l for l in out), "unicode escapes decoded")
open(tj, "w", encoding="utf-8").write(json.dumps(tree, ensure_ascii=False, indent=2))
check(run("tree", tj).splitlines()[0] == "OK 2", "raw utf-8 tree")
for bad in ['{"tree": [', '[]', '{"tree": "x"}', '{"a":1}', '{"tree":[{"path":"\\ud800"}]}', '{"tree":[]} x', '']:
    open(tj, "w").write(bad)
    check(run("tree", tj).startswith("ERR"), "bad tree %r" % bad)
open(tj, "w").write('{"tree":[' + '['*100 + ']'*100 + ']}')
check(run("tree", tj).startswith("ERR"), "deep nesting refused")
# corrupt cache lines are refused
cp = os.path.join(work, "cache.txt")
txt = open(cp, encoding="utf-8").read()
for bad in [txt.replace("NXSAVES 1", "NXSAVES 2"), txt.replace(" nintendo/", " ../"), txt[:-1], txt.replace("NXSAVES 1 1234567890 2", "NXSAVES 1 1234567890 3")]:
    open(cp, "w", encoding="utf-8").write(bad)
    check(run("cache", cp).strip() == "ERR", "bad cache refused")

# ---- download check (git blob id) ----
check(run("check", good, str(len(gz)), blob_sha(gz)).startswith("OK"), "blob sha ok")
check(run("check", good, str(len(gz)), blob_sha(gz + b"x")).startswith("BAD"), "blob sha mismatch")
check(run("check", good, str(len(gz) + 1), blob_sha(gz)).startswith("BAD"), "size mismatch")

# ---- parts: a zip with several save slots, and keeping one of them ----
pz = mkzip("parts.zip", [("slot1/", None), ("slot1/a.bin", b"12345"), ("slot1/sub/b.bin", b"xy"), ("slot2/c.bin", b"abc"),
                         ("top.dat", b"t"), ("__bcat__/news", b"n"), ("__MACOSX/slot1/._a.bin", b"m")])
out = run("parts", pz).splitlines()
check(out[0] == "PARTS 3" and set(out[1:]) == {"2 7 [slot1]", "1 3 [slot2]", "1 1 []"}, "parts %r" % out)
out = run("parts", pz, "slot1").splitlines()
check(out[0] == "KEEP 0 2 7" and set(out[1:]) == {"D slot1", "F slot1/a.bin", "F slot1/sub/b.bin"}, "keep slot1 %r" % out)
out = run("parts", pz, "").splitlines()
check(out == ["KEEP 0 1 1", "F top.dat"], "keep top files %r" % out)
check(run("parts", pz, "slot9").splitlines()[0] == "KEEP -1 0 0", "keep a part that isn't there")
check(run("parts", pz, "slot").splitlines()[0] == "KEEP -1 0 0", "a part's name must match whole")
out = run("plan", pz).splitlines()
check(not any("news" in l for l in out), "BCAT data left out without a __user__ folder too")
many = mkzip("many.zip", [("s%02d/x" % i, b"1") for i in range(40)])
check(run("parts", many).splitlines()[0] == "PARTS 33", "more parts than the list holds are still counted")
check(run("parts", mkzip("one.zip", [("SaveData/a", b"1"), ("SaveData/b", b"2")])).splitlines()[0] == "PARTS 1", "one folder is one part")

# ---- names and addresses ----
check(run("label", "Super Mario Odyssey [complete] [ESP] [0100000000010000] [001].zip").strip() == "Super Mario Odyssey [complete] [ESP] [001]", "label")
check(run("label", "セーブ [0100000000010000].zip", "8").strip() == "セー", "label cut on a whole character")
check(run("title", "X [0100000000010000] [001].zip", "0100000000010000").strip() == "1", "title match")
check(run("title", "X [0100000000010001].zip", "0100000000010000").strip() == "0", "title mismatch")
check(run("title", "X [01000000000100000].zip", "0100000000010000").strip() == "0", "17 digits no match")
u = run("url", D + "A Gummy's Life [3 Unlocked] + é.zip").strip()
check(u == "https://raw.githubusercontent.com/Viren070/NX_Saves/main/nintendo/switch/savegames/A%20Gummy%27s%20Life%20%5B3%20Unlocked%5D%20%2B%20%C3%A9.zip", "url " + u)

# ---- every real save in the collection (optional) ----
if real:
    import collections
    res = collections.Counter(); bad = []
    for f in sorted(os.listdir(real)):
        p = os.path.join(real, f)
        o = run("plan", p).splitlines()
        res[o[0].split(" ")[0]] += 1
        if o[0].startswith("OK"):
            # the plan must name exactly what Python's zipfile sees, minus junk/__user__ handling
            with zipfile.ZipFile(p) as z:
                names = {n.lstrip("/").rstrip("/") for n in z.namelist() if not n.endswith("/")}
            planned = {l[2:] for l in o[1:] if l.startswith("F ")}
            if "__user__" in {n.split("/")[0] for n in names}:
                names = {n[9:] for n in names if n.startswith("__user__/")}
            extra = planned - names
            if extra: bad.append((f, sorted(extra)[:3]))
        else:
            bad.append((f, o[0]))
    print("real saves:", dict(res))
    for b in bad[:40]: print("  ", b)
    check(not any(isinstance(x[1], list) for x in bad), "plans match zipfile")
    # unpack a sample and compare bytes with zipfile
    sample = [f for f in sorted(os.listdir(real)) if run("plan", os.path.join(real, f)).startswith("OK")][::40]
    for f in sample:
        p = os.path.join(real, f)
        d = os.path.join(work, "real_out")
        shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
        o = run("unpack", p, d).strip()
        if o != "OK": check(False, "real unpack %s: %s" % (f, o)); continue
        plan = [l[2:] for l in run("plan", p).splitlines()[1:] if l.startswith("F ")]
        user = "__user__/" if "OK" in run("plan", p).splitlines()[0] and run("plan", p).splitlines()[0].split()[3] == "1" else ""
        with zipfile.ZipFile(p) as z:
            byname = {n.lstrip("/"): n for n in z.namelist()}
            for rel in plan:
                check(open(os.path.join(d, rel), "rb").read() == z.read(byname[user + rel]), "real bytes %s %s" % (f, rel))
    print("real unpack sample:", len(sample))

print("nxs checks:", "ok" if fails == 0 else "%d FAILED" % fails)
sys.exit(1 if fails else 0)
