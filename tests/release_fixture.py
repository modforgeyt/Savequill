"""Writes a fake GitHub "latest release" answer and its savequill.nro for the PC build's tests.
Usage: release_fixture.py ROOT MODE   (MODE: new, old, nodigest, wrongver)"""
import hashlib, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from apps_fixture_nro import nro

root, mode = sys.argv[1], sys.argv[2]
net = os.path.join(root, "net")
os.makedirs(os.path.join(net, "gh"), exist_ok=True)
ver = "1.0.0" if mode == "old" else "9.9.1"
data = nro("9.9.0" if mode == "wrongver" else ver, b"update")
with open(os.path.join(net, "gh", "savequill.nro"), "wb") as f:
    f.write(data)
asset = {"name": "savequill.nro", "size": len(data), "state": "uploaded",
         "browser_download_url": "https://github.com/tester/Savequill/releases/download/v%s/savequill.nro" % ver}
if mode != "nodigest":
    asset["digest"] = "sha256:" + hashlib.sha256(data).hexdigest()
notes = {"name": "notes.txt", "size": 3, "digest": "sha256:" + "00" * 32,
         "browser_download_url": "https://github.com/tester/Savequill/releases/download/v%s/notes.txt" % ver}
with open(os.path.join(net, "release.json"), "w") as f:
    json.dump({"tag_name": "v" + ver, "name": "Savequill " + ver, "draft": False, "prerelease": False,
               "body": "Fixes and \"quotes\" \u00e9", "assets": [notes, asset]}, f)
