"""Made-up game files for the PC tests: item pictures in the formats Nintendo's Zelda games use
(BNTX textures, Tegra block-linear swizzle, Yaz0, SARC, zstd with a dictionary). The pictures are
plain shapes drawn here; nothing comes from a real game.

    make(root, zs_tool)   writes ROOT/romfs/<title id>/... for BOTW and TOTK
"""
import os, struct, subprocess, tempfile

BOTW = "01007EF00011E000"
TOTK = "0100F2C0115B6000"

# ---------- pictures ----------

def shape(w, h, col, kind):
    """RGBA bytes: a filled circle (kind 0), diamond (1) or square (2) with a light centre, on clear."""
    out = bytearray(w * h * 4)
    cx, cy, r = (w - 1) / 2, (h - 1) / 2, min(w, h) * 0.42
    for y in range(h):
        for x in range(w):
            dx, dy = abs(x - cx), abs(y - cy)
            inside = (dx * dx + dy * dy <= r * r) if kind == 0 else (dx + dy <= r * 1.2) if kind == 1 else (max(dx, dy) <= r * 0.9)
            if inside:
                core = dx * dx + dy * dy <= (r * 0.35) ** 2
                c = (255, 255, 240) if core else col
                out[(y * w + x) * 4:(y * w + x) * 4 + 4] = bytes(c) + b"\xff"
    return bytes(out)

def rgb565(c):
    return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | (c[2] >> 3)

def bc1_blocks(rgba, w, h):
    """One colour per 4x4 block (its average of opaque pixels); see-through blocks use BC1's 3-colour mode."""
    out = bytearray()
    for by in range(0, h, 4):
        for bx in range(0, w, 4):
            px = [rgba[((by + y) * w + bx + x) * 4:((by + y) * w + bx + x) * 4 + 4] for y in range(4) for x in range(4)
                  if by + y < h and bx + x < w]
            op = [p for p in px if p[3] >= 128]
            if not op:
                out += struct.pack("<HHI", 0, 0xFFFF, 0xFFFFFFFF)       # c0 <= c1: index 3 = clear
                continue
            avg = tuple(sum(p[i] for p in op) // len(op) for i in range(3))
            c0 = rgb565(avg)
            if c0 == 0xFFFF: c0 = 0xFFFE
            out += struct.pack("<HHI", c0, 0xFFFF, 0) if len(op) == len(px) else struct.pack("<HHI", 0, 0xFFFF, 0xFFFFFFFF)
    return bytes(out)

def bc3_blocks(rgba, w, h):
    out = bytearray()
    for by in range(0, h, 4):
        for bx in range(0, w, 4):
            px = [rgba[((by + y) * w + bx + x) * 4:((by + y) * w + bx + x) * 4 + 4] for y in range(4) for x in range(4)]
            a = [p[3] for p in px]
            idx = 0
            for i, v in enumerate(a):
                idx |= (0 if v >= 128 else 1) << (3 * i)                # a0 = 255, a1 = 0
            op = [p for p in px if p[3] >= 128] or px
            avg = tuple(sum(p[i] for p in op) // len(op) for i in range(3))
            c0 = rgb565(avg)
            out += bytes([255, 0]) + idx.to_bytes(6, "little") + struct.pack("<HHI", c0 | 0, 0, 0)  # BC3 colour: 4-colour, index 0
    return bytes(out)

# ---------- Tegra block linear (TRM's GOB layout) ----------

def swizzle(lin, wblk, hblk, bpp, bh_log2):
    bh = 1 << bh_log2
    gobs_w = (wblk * bpp + 63) // 64
    pitch = gobs_w * 64
    rows = (hblk + 8 * bh - 1) // (8 * bh) * (8 * bh)
    out = bytearray(pitch * rows)
    for y in range(hblk):
        for x in range(wblk):
            xb = x * bpp
            gob = (y // (8 * bh)) * 512 * bh * gobs_w + (xb // 64) * 512 * bh + (y % (8 * bh) // 8) * 512
            a = gob + (xb % 64) // 32 * 256 + (y % 8) // 2 * 64 + (xb % 32) // 16 * 32 + (y % 2) * 16 + xb % 16
            out[a:a + bpp] = lin[(y * wblk + x) * bpp:(y * wblk + x) * bpp + bpp]
    return bytes(out)

# ---------- BNTX ----------

FMT = {"rgba8": (0x0B01, 1, 4), "bc1": (0x1A01, 4, 8), "bc3": (0x1C01, 4, 16)}

def bntx(textures):
    """textures: list of (name, w, h, rgba, fmt, bh_log2). Writes the parts the app reads, at the BNTX offsets."""
    count = len(textures)
    head = 0x20 + 0x10                   # file header, container ("NX  ", count, info pointer)
    info = head
    brti0 = info + 8 * count
    brti0 = (brti0 + 15) & ~15
    blocks, names, datas = [], [], []
    pos = brti0 + 0xA0 * count
    name_off = []
    for t in textures:
        nm = t[0].encode()
        name_off.append(pos)
        names.append(struct.pack("<H", len(nm)) + nm + b"\0")
        pos += len(names[-1])
    pos = (pos + 511) & ~511
    ptrs_off = []
    for t in textures:
        ptrs_off.append(pos)
        pos += 8
    pos = (pos + 511) & ~511
    data_off = []
    for (name, w, h, rgba, fmt, bhl) in textures:
        code, bw, bpp = FMT[fmt]
        wb, hb = (w + bw - 1) // bw, (h + bw - 1) // bw
        lin = rgba if fmt == "rgba8" else (bc1_blocks if fmt == "bc1" else bc3_blocks)(rgba, w, h)
        sw = swizzle(lin, wb, hb, bpp, bhl)
        data_off.append(pos)
        datas.append(sw)
        pos += (len(sw) + 511) & ~511
    b = bytearray(pos)
    b[0:8] = b"BNTX\0\0\0\0"
    struct.pack_into("<I", b, 8, 0x00040000)
    b[0xC:0xE] = b"\xff\xfe"
    b[0x20:0x24] = b"NX  "
    struct.pack_into("<Iq", b, 0x24, count, info)
    for i, (name, w, h, rgba, fmt, bhl) in enumerate(textures):
        code, bw, bpp = FMT[fmt]
        p = brti0 + 0xA0 * i
        struct.pack_into("<q", b, info + 8 * i, p)
        b[p:p + 4] = b"BRTI"
        struct.pack_into("<BBHHH", b, p + 0x10, 1, 1, 0, 0, 1)   # flags, dim, tile mode 0 (block linear), swizzle, mips
        struct.pack_into("<I", b, p + 0x1C, code)
        struct.pack_into("<iiiII", b, p + 0x24, w, h, 1, 1, bhl)
        struct.pack_into("<I", b, p + 0x50, len(datas[i]))
        b[p + 0x58:p + 0x5C] = bytes([2, 3, 4, 5])                 # R G B A
        struct.pack_into("<q", b, p + 0x60, name_off[i])
        struct.pack_into("<q", b, p + 0x70, ptrs_off[i])
        b[name_off[i]:name_off[i] + len(names[i])] = names[i]
        struct.pack_into("<q", b, ptrs_off[i], data_off[i])
        b[data_off[i]:data_off[i] + len(datas[i])] = datas[i]
    return bytes(b)

# ---------- Yaz0, SARC ----------

def yaz0(data):
    out = bytearray(b"Yaz0" + struct.pack(">I", len(data)) + bytes(8))
    i, n = 0, len(data)
    while i < n:
        code_at = len(out)
        out.append(0)
        code = 0
        for bit in range(8):
            if i >= n:
                break
            best, bd = 0, 0
            for d in (4, 1, 8, 256):
                if d > i:
                    continue
                L = 0
                while L < 0x111 and i + L < n and data[i + L] == data[i + L - d]:
                    L += 1
                if L > best:
                    best, bd = L, d
            if best >= 3:
                dd = bd - 1
                if best >= 0x12:
                    out += bytes([dd >> 8, dd & 0xFF, best - 0x12])
                else:
                    out += bytes([((best - 2) << 4) | (dd >> 8), dd & 0xFF])
                i += best
            else:
                code |= 0x80 >> bit
                out.append(data[i])
                i += 1
        out[code_at] = code
    return bytes(out)

def sarc_hash(name, key=0x65):
    h = 0
    for c in name.encode():
        h = (h * key + c) & 0xFFFFFFFF
    return h

def sarc(files):
    """files: dict name -> bytes. Little-endian SARC with a name table."""
    items = sorted(files.items(), key=lambda kv: sarc_hash(kv[0]))
    names = bytearray()
    name_offs = []
    for n, _ in items:
        name_offs.append(len(names))
        names += n.encode() + b"\0"
        while len(names) % 4:
            names.append(0)
    fat = bytearray(b"SFAT" + struct.pack("<HHI", 0xC, len(items), 0x65))
    data = bytearray()
    for (n, d), no in zip(items, name_offs):
        while len(data) % 128:
            data.append(0)
        fat += struct.pack("<IIII", sarc_hash(n), 0x01000000 | (no // 4), len(data), len(data) + len(d))
        data += d
    fnt = b"SFNT" + struct.pack("<HH", 8, 0) + bytes(names)
    data_off = 0x14 + len(fat) + len(fnt)
    data_off = (data_off + 127) & ~127
    total = data_off + len(data)
    head = b"SARC" + struct.pack("<HHIIHH", 0x14, 0xFEFF, total, data_off, 0x100, 0)
    body = head + bytes(fat) + fnt
    return body + bytes(data_off - len(body)) + bytes(data)

# ---------- writing ----------

def _w(p, d):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f:
        f.write(d)

def _zs(zs_tool, data, dict_path=None):
    with tempfile.TemporaryDirectory() as t:
        i, o = os.path.join(t, "in"), os.path.join(t, "out")
        _w(i, data)
        args = [zs_tool, "--dict", dict_path, i, o] if dict_path else [zs_tool, i, o]
        subprocess.run(args, check=True)
        return open(o, "rb").read()

def make(root, zs_tool=None):
    r = os.path.join(root, "romfs")
    # BOTW: UI/StockItem/<actor>.sbitemico, each a Yaz0-packed BNTX
    st = os.path.join(r, BOTW, "UI", "StockItem")
    _w(os.path.join(st, "Item_Fruit_A.sbitemico"), yaz0(bntx([("Item_Fruit_A", 64, 64, shape(64, 64, (220, 60, 60), 0), "bc1", 3)])))
    _w(os.path.join(st, "NormalArrow.sbitemico"), yaz0(bntx([("NormalArrow", 40, 36, shape(40, 36, (90, 160, 230), 1), "rgba8", 2)])))
    _w(os.path.join(st, "Weapon_Sword_070.sbitemico"), yaz0(bntx([("Weapon_Sword_070", 160, 160, shape(160, 160, (170, 120, 240), 2), "bc3", 4)])))
    _w(os.path.join(st, "Item_Cook_A_01.sbitemico"), b"Yaz0" + struct.pack(">I", 999999) + bytes(8) + b"\x00\x00\x01")  # broken
    _w(os.path.join(r, BOTW, "Actor", "Pack", "Obj_KorokNuts.sbactorpack"), b"not looked at")
    if not zs_tool:
        return
    # TOTK: zstd with a dictionary from Pack/ZsDic.pack.zs
    with tempfile.TemporaryDirectory() as t:
        dp = os.path.join(t, "zs.zsdic")
        subprocess.run([zs_tool, "--mkdict", dp], check=True)
        dic = open(dp, "rb").read()
        tr = os.path.join(r, TOTK)
        _w(os.path.join(tr, "Pack", "ZsDic.pack.zs"), _zs(zs_tool, sarc({"zs.zsdic": dic, "readme.txt": b"x"})))
        _w(os.path.join(tr, "UI", "Icon", "Item", "LightBall_Small.bntx.zs"),
           _zs(zs_tool, bntx([("LightBall_Small", 64, 64, shape(64, 64, (250, 220, 90), 0), "rgba8", 3)]), dp))
        _w(os.path.join(tr, "UI", "Icon", "MaterialIcons.sarc.zs"), _zs(zs_tool, sarc({
            "Tex/BombFruit.bntx": bntx([("BombFruit", 48, 48, shape(48, 48, (90, 200, 120), 0), "bc1", 1)]),
            "Tex/Item_Cook_C_17.bntx": bntx([("Item_Cook_C_17", 64, 64, shape(64, 64, (240, 150, 70), 2), "rgba8", 3)]),
            "Tex/notes.txt": b"skipped"}), dp))
        _w(os.path.join(tr, "UI", "Icon", "KeyItemIcons.bntx"), bntx([
            ("Obj_KorokNuts", 32, 32, shape(32, 32, (200, 170, 90), 1), "rgba8", 2),
            ("Obj_WarpDLC", 32, 32, shape(32, 32, (100, 220, 220), 0), "bc1", 0)]))

if __name__ == "__main__":
    import sys
    make(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
