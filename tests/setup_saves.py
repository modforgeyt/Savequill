# Makes fake save folders for the PC test build. Usage: python3 setup_saves.py ROOT
# Needs byml-v2 (github.com/zeldamods/byml-v2) and sortedcontainers on PYTHONPATH for the Odyssey files.
import os, struct, sys, zlib, random
root = sys.argv[1]
random.seed(1)
def w(p, data):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "wb").write(data)
s = os.path.join(root, "saves")
# 1: Splatoon 2, a real-format encrypted and signed version 8 save (made-up values)
import game_fixtures as gf
w(f"{s}/1/save.dat", gf.splat2())
# 2: Splatoon 3, a real-format save made with a made-up key table, and a fake main holding that table
#    (S3_NO_MAIN=1 leaves main out, to test the instructions)
import splat3_ref
w(f"{s}/2/save.dat", splat3_ref.encode(splat3_ref.TEST_TABLE, 0x1234ABCD, splat3_ref.plain(splat3_ref.sample_roots())))
#    S3_FROM_GAME=1 puts main in an nxdumptool ExeFS dump on the SD card and RSDB in the installed game's
#    files (ROOT/romfs), so nothing is copied by hand,
#    S3_FROM_GAME=running puts main where the PC build reads "the running game" (ROOT/running),
#    S3_FROM_GAME=wrong puts a main with another key table in the dump, and keeps the app folder copy unless S3_NO_MAIN.
NXDT_EXEFS = ("nxdt_rw_poc", "NCA FS", "Splatoon 3 [0100C2500FC20800][v917504]", "Program #0", "FS section #1")
S3_GAME = os.environ.get("S3_FROM_GAME", "")
S3_TID = "0100C2500FC20000"
#    S3_FROM_GAME=dump puts both main and RSDB in nxdumptool dumps (ExeFS and RomFS), with no installed game files.
NXDT_ROMFS = NXDT_EXEFS[:-1] + ("FS section #2",)
if S3_GAME in ("1", "dump"):
    w(os.path.join(root, *NXDT_EXEFS, "main"), splat3_ref.make_nso(splat3_ref.TEST_TABLE))
    # a RomFS dump beside it, with a decoy file called main deeper down: the ExeFS one is found first
    w(os.path.join(root, "nxdt_rw_poc", "NCA FS", "Splatoon 3 [0100C2500FC20800][v917504]", "Program #0", "FS section #2", "a", "b", "c", "main"), b"not an nso")
elif S3_GAME == "running":   # the game running, as seen in memory (no main on the SD card or in the game's files)
    w(os.path.join(root, "running", S3_TID, "main"), splat3_ref.make_nso(splat3_ref.TEST_TABLE, compress=False))
elif S3_GAME == "wrong":
    w(os.path.join(root, *NXDT_EXEFS, "main"), splat3_ref.make_nso([x ^ 0x5A5A0001 for x in splat3_ref.TEST_TABLE]))
#    S3_FROM_GAME=builtin (or builtin_<mode>, see gameread_fixture.py) puts made-up encrypted game files,
#    a ticket and prod.keys where the PC build's built-in reader looks, and no main anywhere else.
if S3_GAME.startswith("builtin"):
    import gameread_fixture
    gameread_fixture.make(root, S3_GAME[8:] or "plain", splat3_ref.make_nso(splat3_ref.TEST_TABLE))
if not os.environ.get("S3_NO_MAIN") and S3_GAME not in ("1", "running", "dump") and not S3_GAME.startswith("builtin"):
    w(os.path.join(root, "app", "splatoon3", "main"), splat3_ref.make_nso(splat3_ref.TEST_TABLE))
if os.environ.get("ZS_TOOL") and not os.environ.get("S3_NO_RSDB"):
    rsdb_dir = (os.path.join(root, "romfs", S3_TID, "RSDB") if S3_GAME == "1" else
                os.path.join(root, *NXDT_ROMFS, "RSDB") if S3_GAME == "dump" else os.path.join(root, "app", "splatoon3", "RSDB"))
    splat3_ref.write_rsdb(rsdb_dir, zs_tool=os.environ["ZS_TOOL"])
# 3, 4: Super Mario Odyssey style: CRC32 at 0 over 4..EOF
for n in (3, 4):
    data = bytearray(b"YB\x03\x00" + bytes(range(256)) * 20)
    w(f"{s}/{n}/save.dat", struct.pack("<I", zlib.crc32(bytes(data)) & 0xffffffff) + bytes(data))
    w(f"{s}/{n}/common.bin", b"\x00" * 64)
# 5: other game, no save.dat, nested files
w(f"{s}/5/data/slot1.bin", bytes(range(200)))
w(f"{s}/5/data/slot2.bin", bytes(64))
w(f"{s}/5/config.ini", b"volume=7\n")
# 3: real-layout Odyssey slots (made-up values): 0x10 header + BYML v3, zero padded
import smo_fake
for i, coins in ((0, 345), (1, 12)):
    w(f"{s}/3/File{i}.bin", smo_fake.make(coins))
# 6: Mario Kart 8 Deluxe userdata.dat: SUTC header, CRC32 of 0x48..end at 0x38
mk = bytearray(0x10000)
mk[0:4] = b"SUTC"; struct.pack_into("<I", mk, 8, len(mk))
mk[0x48:0x4C] = b"SUTC"; struct.pack_into("<I", mk, 0x4C, 1)
for off, v in ((0x195C, 1234), (0x1968, 500), (0x1F08, 7), (0x1E94, 2500)):
    struct.pack_into("<I", mk, off, v)
struct.pack_into("<I", mk, 0x38, zlib.crc32(bytes(mk[0x48:])) & 0xffffffff)
w(f"{s}/6/userdata.dat", bytes(mk))
# 7 Miitopia, 8 Tomodachi Life, 9 Breath of the Wild (two slots), 10 Tears of the Kingdom, 11 Bloons TD 5
w(f"{s}/7/main.sav", gf.miitopia())
w(f"{s}/8/Player.sav", gf.ltd())
w(f"{s}/9/0/game_data.sav", gf.botw())
w(f"{s}/9/1/game_data.sav", gf.botw(items=(('NormalArrow', 5),)))
w(f"{s}/9/0/option.sav", bytes(64))
w(f"{s}/10/slot_00/progress.sav", gf.totk())
import btd5_ref
if not os.environ.get("BTD5_NO_DGDATA"):
    w(f"{s}/11/Profile.save", btd5_ref.encode(btd5_ref.profile_bytes()))
    w(f"{s}/11/OldProfile.save", btd5_ref.encode(btd5_ref.profile_bytes()))
w(f"{s}/11/settings.bin", bytes(random.getrandbits(8) for _ in range(4096)))
# 12 Super Mario Bros. Wonder, 13 Luigi's Mansion 2 HD (two profiles), 14 Luigi's Mansion 3
w(f"{s}/12/game_data.sav", gf.wonder())
w(f"{s}/13/profile1.txt", gf.lm2())
w(f"{s}/13/profile3.txt", gf.lm2(treasure=123))
w(f"{s}/14/LM1Aprofile.save", gf.lm3_file(bytes(range(256)) * 14))
w(f"{s}/14/LMnis.save", gf.lm3_file(b"\x01" * 599))
# 15 Link's Awakening, 16 Kirby's Return to Dream Land Deluxe, 17 Hyrule Warriors DE, 18 Princess Peach
# (made-up contents; only Hyrule Warriors has an editor, the rest are backup only)
w(f"{s}/15/savedata0.bin", b"\x0e\0\0\0" + bytes(random.getrandbits(8) for _ in range(24284)))
w(f"{s}/16/save.dat", bytes(random.getrandbits(8) for _ in range(2048)))
w(f"{s}/17/zmha.bin", gf.hwde())
w(f"{s}/17/zmhasd.bin", bytes(4096))
w(f"{s}/18/save.dat", bytes(random.getrandbits(8) for _ in range(2048)))
# 19 Origami King (two files to pick from), 20 Smash Ultimate, 21 Celeste, 22 Animal Crossing (a console-wide
# save with two players: 2.0-format personal files made by acnh_ref.py, and a made-up main.dat)
w(f"{s}/19/data00.bin", gf.pmok())
w(f"{s}/19/data01.bin", gf.pmok(coin=5, books=('', '', '', '')))
w(f"{s}/20/system_data.bin", gf.ssbu())
w(f"{s}/21/0.celeste", gf.celeste())
w(f"{s}/21/settings.celeste", b'<Settings />')
w(f"{s}/22/main.dat", bytes(random.getrandbits(8) for _ in range(4096)))
import acnh_ref
for k, (nm, bells) in enumerate((("Greg", 1234), ("Ana", 70))):
    h, e = acnh_ref.make("2.0", name=nm, wallet=bells)
    w(f"{s}/22/Villager{k}/personalHeader.dat", h)
    w(f"{s}/22/Villager{k}/personal.dat", e)
# 23 Undertale (file0 and the game's spare copy file9)
w(f"{s}/23/file0", gf.undertale())
w(f"{s}/23/file9", gf.undertale())
w(f"{s}/23/undertale.ini", b'[General]\r\nName="Frisk"\r\n')
# 24 Hollow Knight: user1.dat in the old plain kind, user2.dat in the encrypted PC kind
import hk_ref
w(f"{s}/24/user1.dat", hk_ref.make("plain"))
w(f"{s}/24/user2.dat", hk_ref.make("enc"))
w(f"{s}/24/shared.dat", b"{}")
# 25 Pokemon Scarlet: one SwishCrypto main file
import swish_ref
w(f"{s}/25/main", swish_ref.make("sv"))
os.makedirs(os.path.join(root, "shots"), exist_ok=True)
# Save downloader: a fake NX_Saves list (GitHub's tree answer) and its zips, served by plat_host.c.
import hashlib, io, json, zipfile
def _zip(files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for n, d in files:
            z.writestr(n, d)
    return b.getvalue()
_net = os.path.join(root, "net")
_zips = {
    "Some Other Game [Complete Unlocked] [Tester] [0100ABCDEF000000] [001].zip":
        _zip([("data/slot1.bin", b"\xAA" * 300), ("data/slot3.bin", b"new slot"), ("progress.txt", b"100%\n"), (".DS_Store", b"x")]),
    "Some Other Game [Unsafe names] [0100ABCDEF000000] [002].zip": _zip([("../outside.bin", b"x")]),
    "Super Mario Odyssey [complete] [ESP] [0100000000010000] [001].zip": _zip([("File0.bin", b"x")]),
    "Celeste [All chapters] [01002B30028F6000] [001].zip": _zip([("0.celeste", b"<SaveData/>")]),
}
_tree = [{"path": "README.md", "mode": "100644", "type": "blob", "sha": hashlib.sha1(b"blob 1\0x").hexdigest(), "size": 1},
         {"path": "nintendo/switch/savegames", "mode": "040000", "type": "tree", "sha": "0" * 40}]
for _n, _d in _zips.items():
    w(os.path.join(_net, "raw", _n), _d)
    _tree.append({"path": "nintendo/switch/savegames/" + _n, "mode": "100644", "type": "blob",
                  "sha": hashlib.sha1(b"blob %d\0" % len(_d) + _d).hexdigest(), "size": len(_d)})
w(os.path.join(_net, "tree.json"), json.dumps({"sha": "x", "url": "x", "tree": _tree, "truncated": False}).encode())
# Item pictures on the "SD card" for Hollow Knight (made here: plain shapes, no game art).
try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = None
if Image:
    pd = os.path.join(root, "app", "pictures", "0100633007D48000")
    os.makedirs(pd, exist_ok=True)
    cols = [(230, 190, 60), (90, 170, 230), (120, 210, 120), (200, 120, 220), (240, 120, 90), (180, 180, 190)]
    for i, name in enumerate(["gathering_swarm", "wayward_compass", "grubsong", "stalwart_shell", "baldur_shell", "fury_of_the_fallen"]):
        im = Image.new("RGBA", (96, 96), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.ellipse((8, 8, 88, 88), fill=cols[i] + (255,))
        d.polygon([(48, 18), (74, 70), (22, 70)], fill=(255, 255, 255, 200))
        im.save(os.path.join(pd, name + ".png"))
    # a file that is not a picture, and one far too big: both must be skipped safely
    open(os.path.join(pd, "grubsong.jpg"), "wb").write(b"not a picture")
    Image.new("RGB", (2000, 8)).save(os.path.join(pd, "stalwart_shell_big.png"))
# Game files with item pictures for BOTW and TOTK (made-up shapes in the games' file formats).
import fake_romfs
fake_romfs.make(root, os.environ.get("ZS_TOOL"))
# 26 to 32: the 0.16.0 editors, made-up saves in each game's format. The PC build lists them only
# with HOST_EXTRA=1, so the older scripts keep their positions in the save list.
def _crc16(d):
    t = []
    for i in range(256):
        c = i
        for _ in range(8): c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
        t.append(c)
    c = 0
    for b in d: c = t[(b ^ c) & 0xFF] ^ (c >> 8)
    return c
def lgpe_save():
    ofs = [0,0xE00,0x1000,0x1200,0x2A00,0x4C00,0x5600,0x5800,0x5A00,0x5C00,0x45400,0x45600,0x46600,0x47800,0x47A00,0x4DC00,0x4DE00,0x4E000,0x4E200,0xB7A00,0xB7C00]
    ln = [0xD90,0x200,0x168,0x1800,0x20E8,0x930,0x4,0x130,0x12,0x3F7A0,0x8,0xE90,0x10A4,0xF0,0x6010,0x200,0x98,0x68,0x69780,0xB0,0x940]
    d = bytearray(0x100000)
    struct.pack_into("<I", d, 0xB8610, 0x42454546)
    for k, (item, n) in enumerate(((17, 5), (18, 2))): struct.pack_into("<I", d, k * 4, item | n << 15)
    struct.pack_into("<I", d, 0x818, 4 | 30 << 15)          # 30 Poke Balls
    struct.pack_into("<I", d, 0x4C04, 3000)
    for i in range(21):
        struct.pack_into("<IHH", d, 0xB8614 + i * 8, ln[i], i, _crc16(d[ofs[i]:ofs[i] + ln[i]]))
    return bytes(d)
def hades_save(gems=12):
    def S(x): return b"S" + struct.pack("<I", len(x)) + x
    def N(v): return b"N" + struct.pack("<d", v)
    def T(pairs): return b"T" + struct.pack("<II", 0, len(pairs)) + b"".join(k + v for k, v in pairs)
    raw = b"\x01" + T([(S(b"GameState"), T([(S(b"Resources"), T([(S(b"Gems"), N(gems)), (S(b"MetaPoints"), N(40))]))]))])
    lz = bytes([0xF0]) + bytes([255] * ((len(raw) - 15) // 255)) + bytes([(len(raw) - 15) % 255]) + raw
    def P(x): return struct.pack("<I", len(x)) + x
    body = struct.pack("<IQ", 16, 0) + P(b"Location_Home") + bytes(14) + struct.pack("<I", 0) + P(b"DeathArea") + P(b"DeathArea") + P(lz)
    return b"SGB1" + struct.pack("<I", zlib.adler32(body)) + body
w(f"{s}/26/savedata.bin", lgpe_save())
w(f"{s}/27/Saved Games/Hades/Profile1.sav", hades_save())
w(f"{s}/27/Saved Games/Hades/Profile1.sjson", b"{\n  X = 1280\n}\n")
w(f"{s}/28/gameslot", b'{"gameSlots":[{"gameType":"Normal","willGold":1500},null],"globalAchievementStats":{}}')
w(f"{s}/29/Farm_123/Farm_123", b'<?xml version="1.0" encoding="utf-8"?><SaveGame><player><name>Greg</name><money>500</money>'
  b'<farmingLevel>1</farmingLevel><experiencePoints><int>120</int><int>0</int><int>0</int><int>0</int><int>0</int><int>0</int>'
  b'</experiencePoints></player><goldenWalnuts>0</goldenWalnuts></SaveGame>')
w(f"{s}/29/Farm_123/SaveGameInfo", b'<?xml version="1.0" encoding="utf-8"?><Farmer><money>500</money></Farmer>')
_cup = b'{"inventories":{"playerOne":{"money":3,"_weapons":[1456773641],"_supers":[],"_charms":[]},"playerTwo":{"money":0,"_weapons":[1456773641],"_supers":[],"_charms":[]}},"_isHardModeAvailable":false,"unlockedBlackAndWhite":false,"unlocked2Strip":false}'
w(f"{s}/30/cuphead_player_data_v1_slot_0.sav", _cup + bytes(65536 - len(_cup)))
w(f"{s}/31/SlotA.save", b'{"m_characterStats":{"Pilot":{"stats":{"META_CURRENCY":25.0}}},"m_flags":["ACHIEVEMENT_COMPLETE_FOUR_PASTS"]}')
w(f"{s}/32/preferences/STSDataVagabond", b'{\n  "WIN_COUNT": "2",\n  "ASCENSION_LEVEL": "3",\n  "HIGHEST_SCORE": "900"\n}')
w(f"{s}/33/UserProfile", b'<?xml version="1.0" encoding="utf-8"?><UserProfile><name>Greg</name><coins>12</coins><totalCollectedCoins>2</totalCollectedCoins></UserProfile>')
w(f"{s}/34/savedata.sav", b'[save]\r\nmaster_key="1.000000"\r\nsilver_key="2.000000"\r\nkey="3.000000"\r\nhealing_potion="4.000000"\r\ndrop_dragoncoin="250.000000"\r\n')
_sk = b"YCFS=1\nuSaveID=1\nuPlayerMoney_1=1035\nuPlayerMoney_2=0\nuPlayerMoney_3=500\n"
w(f"{s}/35/saveData.bin", _sk + bytes(4096 - len(_sk)))
