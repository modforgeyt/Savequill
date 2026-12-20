"""Writes a fake Apps list and release files for the PC build's tests.
Usage: apps_fixture.py ROOT MODE   (MODE: good, badsha, installed)"""
import hashlib, json, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from apps_fixture_nro import nro

root, mode = sys.argv[1], sys.argv[2]
net = os.path.join(root, "net")
os.makedirs(os.path.join(net, "gh"), exist_ok=True)
apps = []
for app_id, name, ver, desc in (("quillbox", "Quillbox", "1.0.0", "A test app from the same maker."),
                                ("savequill", "Savequill", "9.9.0", "This app.")):
    data = nro(ver, app_id.encode())
    with open(os.path.join(net, "gh", app_id + ".nro"), "wb") as f:
        f.write(data)
    h = hashlib.sha256(data).hexdigest()
    if mode == "badsha" and app_id == "quillbox":
        h = "ab" * 32
    apps.append({"id": app_id, "name": name, "version": ver, "description": desc,
                 "url": "https://github.com/tester/%s/releases/download/v%s/%s.nro" % (app_id, ver, app_id),
                 "sha256": h, "size": len(data)})
# An entry pointing at another account is left out by the app.
apps.append({"id": "evil", "name": "Evil", "version": "1.0", "url": "https://github.com/someone/evil/releases/download/v1/evil.nro",
             "sha256": "cd" * 32, "size": 100})
with open(os.path.join(net, "apps.json"), "w") as f:
    json.dump({"apps": apps}, f)
if mode == "installed":
    d = os.path.join(root, "switch", "quillbox")
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "quillbox.nro"), "wb") as f:
        f.write(nro("0.9.0", b"old"))
