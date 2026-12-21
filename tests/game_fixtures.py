"""Made-up saves in the real layouts, for the tests. Values are invented; no real save is copied."""
import os, struct, zlib

def splat2_plain(money=123456, snails=42, level0=29, chunks=((1, 5), (7, 12), (13, 999)),
                 tickets=((0, -1, 5), (4, 3, 2), (6, -1, 99)), hero=(1234, 7)):
    """The decoded body of a version 8 Splatoon 2 save. Empty chunk and ticket slots are
    { -1, 0 } and { -1, -1, 0 }, as in a real save from NX_Saves."""
    p = bytearray(0x10 + 0x88D50)
    struct.pack_into('<I', p, 0, 8)
    struct.pack_into('<I', p, 0x25788, money)
    struct.pack_into('<I', p, 0x2578C, snails)
    struct.pack_into('<I', p, 0x2B220, level0)
    for i in range(0x40):
        cid, amt = chunks[i] if i < len(chunks) else (-1, 0)
        struct.pack_into('<iI', p, 0x25048 + 8 * i, cid, amt)
        t = tickets[i] if i < len(tickets) else (-1, -1, 0)
        struct.pack_into('<iiI', p, 0x25248 + 12 * i, *t)
    struct.pack_into('<II', p, 0x3CBC4, *hero)   # Hero Mode Power Eggs and Sardinium
    return bytes(p)

def splat2(**kw):
    """An encrypted, signed version 8 Splatoon 2 save.dat (uses splat2_ref.py and `cryptography`)."""
    import splat2_ref
    here = os.path.dirname(os.path.abspath(__file__))
    tabs = splat2_ref.load_tabs(os.path.join(here, '..', 'source', 'splat2.c'))
    return splat2_ref.encode(splat2_plain(**kw), bytes(range(32)), tabs)

def miitopia(size=0x125000):
    b = bytearray((i * 7) & 0xFF for i in range(size))
    for i in range(196):
        b[0x3C + i] = i % 50
    b[0x3C + 5] = 150                      # over the usual 99
    struct.pack_into('<H', b, 0x144, 0x0007)
    struct.pack_into('<I', b, 0x2B4, 0xFFFFFFFF)  # already all
    b[0x110] = 0x10
    struct.pack_into('<I', b, 0x124F6C, 0x80000001)
    struct.pack_into('<I', b, 0x34, 5000)
    struct.pack_into('<HH', b, 0x38, 12, 34)
    struct.pack_into('<H', b, 0x84A, 3)
    for i in range(15):
        b[0x2E80 + i] = i
    return bytes(b)

def lm2_crc(d):
    """Luigi's Mansion 2 HD: CRC-32 starting at 0 with no final XOR (TollyH/LM2_SaveEditor)."""
    return zlib.crc32(bytes(d), 0xFFFFFFFF) ^ 0xFFFFFFFF

# TollyH's own test vector: a title screen section after its data CRC, whose CRC is 0x06EC6C0A.
LM2_TITLE = bytes([0x7B, 0x0C, 0x27, 0x49, 0x05, 0x00, 0x19, 0xD7, 0xE9, 0x02, 0x00, 0x20, 0x06, 0x01, 0x04,
                   0x83, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00])

def lm2(treasure=5000):
    """A Luigi's Mansion 2 HD profile (made-up values): A-1 cleared on silver, a few gems and ghosts."""
    b = bytearray(0xF44)
    b[4:0x1A] = LM2_TITLE
    struct.pack_into('<II', b, 0x1E, 0x3DAAEBA5, 3)
    for i in range(60):
        b[0x0862 + i] = 1          # locked
        b[0x089E + i] = 0xFF       # no grade
        b[0x08DA + i] = 0xFF
    b[0x0826] = 1; b[0x0862] = 0; b[0x089E] = 1   # A-1 cleared, open, silver
    b[0x0863] = 0                                  # A-2 open
    b[0x0E1D + 7] = 1; b[0x0E1D + 13 + 11] = 1     # Gloomy Manor gem 1, Haunted Towers gem 2
    b[0x0C22 + 12] = 14                            # 14 Greenies
    b[0x0D0F + 40] = 2; b[0x0D3C + 40] = 3         # Bomb Brothers caught 3 times
    b[0x0EB9] = 1
    struct.pack_into('<i', b, 0x0EBD, treasure)
    b[0x0EC9] = 1; b[0x0ECB] = 2
    b[0x0F3B:0x0F44] = bytes([1, 1, 1, 0, 0, 2, 2, 2, 0])  # settings
    struct.pack_into('<I', b, 0, lm2_crc(b[4:0x1A]))
    struct.pack_into('<I', b, 0x1A, lm2_crc(b[0x1E:]))
    return bytes(b)

def hwde(rupees=1234):
    # Hyrule Warriors: Definitive Edition zmha.bin: size at 0x0C, plain little-endian values.
    import random
    rnd = random.Random(7)
    d = bytearray(rnd.getrandbits(8) for _ in range(252132))
    struct.pack_into('<IIII', d, 0, 0x15102600, 0, 0, len(d))
    for i in range(31):                       # every character off, level 1
        d[0x33084 + i * 0x30] = 0
        d[0x33084 + i * 0x30 + 0x10] = 1
    d[0x33084] = 1; d[0x33094] = 5            # Link unlocked, level 5
    d[0x330b4] = 1                            # Zelda unlocked
    struct.pack_into('<I', d, 0x2B8, rupees)
    for o in range(0x1AFE, 0x1BCA, 2):
        struct.pack_into('<H', d, o, 0)
    struct.pack_into('<H', d, 0x1AFE, 5)      # Metal Plate
    struct.pack_into('<H', d, 0x1B24, 1200)   # Ganon's Mane, above 999
    for o in range(0x2620, 0x26A1):
        d[o] = 0
    d[0x2620] = 3                             # Weird Egg
    d[0x2692] = 120                           # Bronze Gratitude Crystal (Fire), above 99
    return bytes(d)

def wonder():
    """Super Mario Bros. Wonder game_data.sav (made-up values; hashes from SMBW-SaveGame-Editor)."""
    return gamedata([(0, 0x5D3EC9B4, 0), (0, 0x89F1CC52, 1), (2, 0x17F0BB21, 85), (2, 0xF4EE6827, 119), (2, 0x12345678, 7)])

def lm3_file(body):
    """Luigi's Mansion 3 .save header: CRC-32 of 0x8 to the end at 0, that length at 4."""
    return struct.pack('<II', zlib.crc32(body) & 0xFFFFFFFF, len(body)) + body

def murmur3(s, seed=0):
    d = s.encode(); n = len(d); h = seed; c1, c2 = 0xcc9e2d51, 0x1b873593; M = 0xFFFFFFFF
    rot = lambda x, k: ((x << k) | (x >> (32 - k))) & M
    i = 0
    while i + 4 <= n:
        k = struct.unpack_from('<I', d, i)[0]
        k = rot((k * c1) & M, 15) * c2 & M
        h = (rot(h ^ k, 13) * 5 + 0xe6546b64) & M
        i += 4
    k = 0; t = n & 3
    if t == 3: k ^= d[i + 2] << 16
    if t >= 2: k ^= d[i + 1] << 8
    if t >= 1:
        k ^= d[i]; k = rot((k * c1) & M, 15) * c2 & M; h ^= k
    h ^= n; h ^= h >> 16; h = h * 0x85ebca6b & M; h ^= h >> 13; h = h * 0xc2b2ae35 & M; h ^= h >> 16
    return h

def gamedata(entries):
    """entries: list of (type, path, value). Scalars keep the value; arrays (types 3 and 17) take a
    list and are stored after the table. Returns a gamedata .sav."""
    by_type = {}
    for t, path, v in entries:
        by_type.setdefault(t, []).append((path, v))
    table = []
    for t in sorted(by_type):
        table.append([0, t])
        for path, v in by_type[t]:
            table.append([murmur3(path) if isinstance(path, str) else path, path, t, v])
    end = 0x20 + 8 * len(table)
    data = bytearray()
    out = bytearray(0x20)
    out[0:4] = b'\x04\x03\x02\x01'
    struct.pack_into('<II', out, 4, 0x0478C, end)
    for row in table:
        if row[0] == 0:
            out += struct.pack('<II', 0, row[1]); continue
        h, path, t, v = row
        if t in (3, 7, 17):
            off = end + len(data)
            data += struct.pack('<I', len(v))
            for x in v:
                data += struct.pack('<i', x) if t == 3 else struct.pack('<I', x) if t == 7 else x.encode().ljust(64, b'\0')
            out += struct.pack('<II', h, off)
        elif t == 4:
            out += struct.pack('<If', h, v)
        else:
            out += struct.pack('<II', h, v & 0xFFFFFFFF)
    return bytes(out + data)

LTD_LOCK = murmur3('Lock')

def ltd(money=123456, money_type=20, items=True):
    e = [(2, 'Player.BootNum', 9), (money_type, 'Player.Money', money), (20, 'Player.Currency', 1)]
    if not items:
        return gamedata(e)
    food_q = [0] * 465; food_q[4] = 3; food_q[126] = -1        # Anpan x3; Apple: -1 reads as 0
    cl_q = [0] * (1078 * 16); cl_q[685 * 16 + 1] = 1           # 5-panel cap: 1 of 6 colours
    for j in range(6): cl_q[114 * 16 + j] = 2                  # ABC sweatshirt: all 6
    set_q = [0] * (348 * 16)
    e += [(7, 'Player.FoodInfo.State', [LTD_LOCK] * 465), (3, 'Player.FoodInfo.OwnNum', food_q),
          (7, 'Player.ClothInfo.OwnInfoArray.State', [LTD_LOCK] * len(cl_q)), (3, 'Player.ClothInfo.OwnInfoArray.OwnNum', cl_q),
          (7, 'Player.CoordinateInfo.OwnInfoArray.State', [LTD_LOCK] * len(set_q)),
          (3, 'Player.CoordinateInfo.OwnInfoArray.OwnNum', set_q),
          (6, 'Player.GoodsInfo2.9VDryBattery.State', LTD_LOCK), (2, 'Player.GoodsInfo2.9VDryBattery.OwnNum', 0),
          (6, 'Player.InteriorRoomStyleInfo.Game00.State', LTD_LOCK), (2, 'Player.InteriorRoomStyleInfo.Game00.OwnNum', 0),
          (0, 'Player.InteriorRoomStyleInfo.Game00.IsNewlyOwned', 1), (6, 'Player.InteriorRoomStyleInfo.Game01.State', LTD_LOCK),
          (2, 'Player.InteriorRoomStyleInfo.Game01.OwnNum', 1), (0, 0x9E24E1F0, 0)]
    g = gamedata(e)
    return g

def totk():
    return gamedata([
        (2, 'PlayerStatus.CurrentRupee', 9142), (2, 'PlayerStatus.MaxLife', 148),
        (4, 'PlayerStatus.MaxStamina', 2200.0), (4, 'PlayerStatus.MaxEnergy', 39000.0),
        (2, 'HorseInnMemberPoint', 40),
        (17, 'Pouch.Material.Content.Name', ['LightBall_Small', 'BombFruit', '', '']),
        (3, 'Pouch.Material.Content.StockNum', [790, 105, -1, -1]),
        (3, 'Pouch.Material.Content.GetOrder', [1, 2, 7, 7]),
        (17, 'Pouch.Food.Content.Name', ['Item_Cook_C_17', 'Item_RoastFish_04', '']),
        (3, 'Pouch.Food.Content.StockNum', [1, 2, -1]),
        (17, 'Pouch.Arrow.Content.Name', ['NormalArrow', '']),
        (3, 'Pouch.Arrow.Content.StockNum', [743, -1]),
        (17, 'Pouch.SpecialParts.Content.Name', ['SpObj_WindGenerator_Capsule_A_01']),
        (3, 'Pouch.SpecialParts.Content.StockNum', [99]),
        (17, 'Pouch.KeyItem.Content.Name', ['Obj_SageSoulPlus_Rito', 'Obj_WarpDLC', 'Obj_KorokNuts']),
        (3, 'Pouch.KeyItem.Content.StockNum', [-1, 3, 6]),
    ])

BOTW = dict(RUPEES=0x23149bf8, MONS=0xce7afed3, HEARTS=0x2906f327, STAMINA=0x3adff047, GERUDO=0x97f925c3,
            GORON=0xf1cf4807, RITO=0xfda0cde4, ITEMS=0x5f283289, QTY=0x6a09fc59)

def botw(items=(('Weapon_Sword_070', 4000), ('NormalArrow', 346), ('Item_Fruit_A', 242),
                ('Item_Cook_A_01', 1), ('Obj_KorokNuts', 12), ('Armor_001_Head', 5))):
    """A Switch (little-endian) v1.0 game_data.sav: 896976 bytes, header 0x24e2."""
    size = 896976
    b = bytearray(size)
    struct.pack_into('<II', b, 0, 0x24e2, 0xFFFFFFFF)
    p = 0x0C
    def put(h, v):
        nonlocal p
        struct.pack_into('<I', b, p, h)
        b[p + 4:p + 8] = v if isinstance(v, (bytes, bytearray)) else struct.pack('<I', v & 0xFFFFFFFF)
        p += 8
    put(BOTW['RUPEES'], 32268); put(BOTW['MONS'], 1500); put(BOTW['HEARTS'], 108)
    put(BOTW['STAMINA'], struct.unpack('<I', struct.pack('<f', 3000.0))[0])
    put(BOTW['GERUDO'], 2); put(BOTW['GORON'], 3); put(BOTW['RITO'], 2)
    for i in range(420):
        name = items[i][0].encode().ljust(64, b'\0') if i < len(items) else bytes(64)
        for j in range(16):
            put(BOTW['ITEMS'], name[j * 4:j * 4 + 4])
    for i in range(420):
        put(BOTW['QTY'], items[i][1] if i < len(items) else 0)
    while p + 8 <= size:  # filler entries with an unused hash
        put(0x11111111, 0)
    return bytes(b)

def splat3_files(d):
    """Splatoon 3 saves made with a made-up key table, plus fake main files (splat3_ref.py)."""
    import splat3_ref as r
    t = r.TEST_TABLE
    out = {
        'splat3.dat': r.encode(t, 0x1234ABCD, r.plain(r.sample_roots())),
        'splat3_dup.dat': r.encode(t, 7, r.plain(r.sample_roots(dup_money=True))),
        's3_main.nso': r.make_nso(t),
        's3_main_raw.nso': r.make_nso(t, compress=False),
        's3_main_two.nso': r.make_nso(t, tables_at=(0x5520, 0x5700)),
        's3_main_none.nso': r.make_nso(t, tables_at=()),
    }
    for name, data in out.items():
        open(os.path.join(d, name), 'wb').write(data)
    r.write_table(os.path.join(d, 's3_table.txt'), t)
    zs = os.environ.get('ZS_TOOL')
    if zs:
        r.write_rsdb(os.path.join(d, 'rsdb'), zs_tool=zs)
        open(os.path.join(d, 'rsdb_weapons.byml'), 'wb').write(r.byml_v7(r.RSDB['WeaponInfoMain']))
        open(os.path.join(d, 's3_main_noabil.nso'), 'wb').write(r.make_nso(t, abilities=None))
    open(os.path.join(d, 's3_table.bin'), 'wb').write(b''.join(v.to_bytes(4, 'little') for v in t))


def pmok(coin=1234, hp=40, hp_max=50, books=('O_BOOK_EARTH', '', '', '')):
    """Paper Mario: The Origami King data00.bin: pretty-printed JSON with \r\n, then the CRC-32 of it as 8 hex digits."""
    import json, zlib
    bag = {'0': {'itemId': 'HAMMER', 'usedEndurance': 120, 'usedBreakRate': 0, 'type': 0},
           '1': {'itemId': 'KINOKO', 'stackCount': 3, 'type': 4},
           '2': {'itemId': 'IRON_BOOTS', 'usedEndurance': 7, 'usedBreakRate': 0, 'type': 1},
           '3': {'itemId': '', 'stackCount': 0, 'type': -1},
           '4': {'itemId': 'FIRE_FLOWER', 'stackCount': 9, 'type': 4}}
    magic = {str(i): {'itemId': x, 'usedEndurance': 0, 'usedBreakRate': 0, 'type': 3 if x else -1}
             for i, x in enumerate(books)}
    d = {'Header': {'version': '201705160000', 'playSec': 1, 'mapName': 'W1G1_KinokoTown'},
         'Pouch': {'coin': coin, 'hp': hp, 'hp_max': hp_max, 'confetti_paper': 123.0, 'confetti_paper_max': 500.0,
                   'kinopio_point': 7, 'use_coin': 99, 'record': {'game_over_count': 2, 'total_get_coin': 5},
                   'equipment': {'hammer': 0, 'boots': 2, 'amulet': -1, 'bag': bag, 'magic': magic}}}
    body = json.dumps(d, indent=4).replace('\n', '\r\n').encode()
    return body + ('%08x' % zlib.crc32(body)).encode()


def ssbu(gold=5000):
    """Smash Ultimate system_data.bin: fixed size, plain little-endian numbers."""
    b = bytearray(5982968)
    b[0x5506DC:0x5506E0] = gold.to_bytes(4, 'little')
    b[0x4831E4:0x4831E8] = (777).to_bytes(4, 'little')
    b[0x4C40D8:0x4C40DB] = (12).to_bytes(3, 'little')
    b[0x5506CC] = 3
    b[0x4831C0] = 5
    b[0x4831CE:0x4831D0] = (20).to_bytes(2, 'little')
    return bytes(b)


def celeste(compact=False):
    """Celeste 0.celeste: XML from .NET's serializer, with a BOM and two-space indent."""
    rows = ['<?xml version="1.0" encoding="utf-8"?>',
            '<SaveData xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">', '  <Version>1.2.2.1</Version>',
            '  <CheatMode>false</CheatMode>', '  <AssistMode>false</AssistMode>', '  <Assists>',
            '    <GameSpeed>10</GameSpeed>', '    <Invincible>true</Invincible>',
            '    <InfiniteStamina>false</InfiniteStamina>', '  </Assists>', '  <Name>Madeline</Name>',
            '  <TotalDeaths>41</TotalDeaths>', '  <TotalStrawberries>12</TotalStrawberries>',
            '  <TotalGoldenStrawberries>0</TotalGoldenStrawberries>', '  <TotalJumps>900</TotalJumps>',
            '  <TotalWallJumps>80</TotalWallJumps>', '  <TotalDashes>300</TotalDashes>', '  <Areas>']
    # chapters as the real save writes them: the prologue (no cassette or hearts), Forsaken City with
    # its cassette and A-side heart, and Core with nothing yet
    for area, cas, hearts in ((0, 'false', ('false',) * 3), (1, 'true', ('true', 'false', 'false')), (9, 'false', ('false',) * 3)):
        rows.append('    <AreaStats ID="%d" Cassette="%s">' % (area, cas))
        rows.append('      <Modes>')
        for h in hearts:
            rows.append('        <AreaModeStats TotalStrawberries="0" Completed="false" Deaths="0" HeartGem="%s">' % h)
            rows += ['          <Strawberries />', '          <Checkpoints />', '        </AreaModeStats>']
        rows += ['      </Modes>', '    </AreaStats>']
    rows += ['  </Areas>', '</SaveData>']
    if compact:
        rows = [r.strip() for r in rows]
    return '﻿'.encode() + ('' if compact else '\r\n').join(rows).encode()

def undertale(space=True, crlf_end=False):
    """Undertale file0: a name, then 548 numbers, one per CR LF line, written as "4 ". Line 549 is the
    play time, which the game can write as a decimal. Values from a Genocide-route save."""
    vals = {2: 4, 3: 32, 4: 20, 5: 16, 6: 3, 7: 10, 8: 3, 9: 4, 10: 100, 11: 79, 12: 22, 13: 1, 15: 1, 17: 1,
            19: 1, 21: 4, 23: 3, 25: 11, 29: 13, 30: 12, 36: 13, 232: 22, 233: 21, 331: 14, 543: 21, 548: 31}
    rows = ['Frisk']
    for k in range(2, 550):
        rows.append('2.41612e+006 ' if k == 549 else str(vals.get(k, 0)) + (' ' if space else ''))
    return '\r\n'.join(rows).encode() + (b'\r\n' if crlf_end else b'')

if __name__ == '__main__':
    import sys
    d = sys.argv[1]
    splat3_files(d)
    for name, data in (('splat2.dat', splat2()), ('miitopia.sav', miitopia()), ('ltd.sav', ltd()),
                       ('ltd_badtype.sav', ltd(money_type=2)), ('totk.sav', totk()), ('botw.sav', botw()),
                       ('lm2.txt', lm2()), ('wonder.sav', wonder()), ('zmha.bin', hwde()),
                       ('pmok.bin', pmok()), ('ssbu.bin', ssbu()), ('celeste.xml', celeste()),
                       ('celeste_compact.xml', celeste(compact=True)),
                       ('undertale0', undertale()), ('undertale_nospace', undertale(space=False, crlf_end=True))):
        open(os.path.join(d, name), 'wb').write(data)
    import acnh_ref as ac
    for ver, name in (('2.0', 'acnh20.bin'), ('3.0', 'acnh30.bin')):
        h, e = ac.make(ver)
        open(os.path.join(d, name), 'wb').write(h + e)
    h, e = ac.make('2.0')
    bad = bytearray(e); bad[0x40000] ^= 1                                  # breaks a hash
    open(os.path.join(d, 'acnh_badhash.bin'), 'wb').write(h + bytes(bad))
    hv = bytearray(h); hv[14] = 40                                         # unknown save revision
    open(os.path.join(d, 'acnh_badver.bin'), 'wb').write(bytes(hv) + e)
    import hk_ref as hk
    for kind in ('plain', 'bom', 'enc'):
        open(os.path.join(d, 'hk_%s.dat' % kind), 'wb').write(hk.make(kind))
    e = bytearray(hk.make('enc')); e[100] = ord('A') if e[100] != ord('A') else ord('B')
    open(os.path.join(d, 'hk_badpad.dat'), 'wb').write(bytes(e))              # decrypts to bad padding or JSON
    open(os.path.join(d, 'hk_notsave.dat'), 'wb').write(b'{"other": {"geo": 1}}')
    import swish_ref as sw
    for g in ('swsh', 'sv', 'la'):
        open(os.path.join(d, 'pk_%s.main' % g), 'wb').write(sw.make(g))
    raw = bytearray(sw.make('sv')); raw[50] ^= 1
    open(os.path.join(d, 'pk_badhash.main'), 'wb').write(bytes(raw))           # hash doesn't match
    body = sw.make('sv')[:-35]
    open(os.path.join(d, 'pk_short.main'), 'wb').write(body + sw.digest(body))  # good hash, last block cut short
    open(os.path.join(d, 'pk_none.main'), 'wb').write(sw.encode(sw._filler()))  # no money blocks at all
    import btd5_ref as b5
    good = b5.encode(b5.profile_bytes())
    bad = bytearray(good)
    bad[40] ^= 1
    for name, data in (('btd5.save', good), ('btd5_indent.save', b5.encode(b5.profile_bytes(indent=1), upper=True)),
                       ('btd5_bad.save', bytes(bad)), ('btd5_notjson.save', b5.encode(b'{"a":1} trailing')),
                       ('btd5_array.save', b5.encode(b'[1,2]'))):
        open(os.path.join(d, name), 'wb').write(data)
