"""Made-up game files for testing the built-in game reader (source/gameread.c) on a PC.

Writes, under ROOT, what the PC build reads in place of the console's (see tests/plat_host.c):
  switch/prod.keys              made-up keys (never real ones)
  contents/<TITLEID>.nca        an NCA3 program file whose ExeFS holds main, rtld and main.npdm
  es/common/ticket_list.bin     the ticket list, with the game's ticket among others
  es/common/ticket.bin
  es/memory.bin                 the ticket service's memory, with the volatile ticket key in it
  expected_main.bin             what the reader should return

Usage: gameread_fixture.py ROOT MODE, where MODE is one of
  plain      plaintext common ticket
  v21        volatile ticket, 21.0.0+ key entry (path hash, key, counter)
  v9         volatile ticket, 9.0.0 to 20.x key entry pair
  keyarea    no rights ID: the key comes from the NCA's key area
  nokeys     no prod.keys
  oldkeys    prod.keys without the titlekek this update needs
  wrongkeys  prod.keys with another console's header_key
  wrongtk    the ticket's titlekey is wrong
  personal   the only ticket is personalized
  noticket   no ticket for the game
  nomem      volatile ticket, ticket service memory can't be read
Also: gameread_fixture.py fat IMAGE (FAT32) or fat16 IMAGE writes a FAT image holding
/save/80000000000000e1 (and a few other files) for the FAT reader test.
"""
import hashlib, os, shutil, struct, sys
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

TID = 0x0100C2500FC20000
UPD = TID | 0x800
GEN = 0x10              # NCA key generation; master key revision 0x0f
REV = GEN - 1

HEADER_KEY = bytes(range(0x20, 0x40))
TITLEKEK = bytes(range(0x40, 0x50))
KAEK = bytes(range(0x50, 0x60))
TITLEKEY = bytes(range(0x60, 0x70))
SECT_KEY_KA = bytes(range(0x70, 0x80))


def ecb_enc(key, data):
    e = Cipher(algorithms.AES(key), modes.ECB()).encryptor()
    return e.update(data) + e.finalize()


def ctr(key, counter, data):
    c = Cipher(algorithms.AES(key), modes.CTR(counter)).encryptor()
    return c.update(data) + c.finalize()


def gf_mul(t):
    v = int.from_bytes(t, 'little') << 1
    if v >> 128:
        v = (v & ((1 << 128) - 1)) ^ 0x87
    return v.to_bytes(16, 'little')


def xts_enc_nintendo(key, data, sector0=0):
    """AES-128-XTS with the Switch's big-endian sector number as the tweak."""
    k1, k2 = key[:16], key[16:]
    out = bytearray()
    for s in range(len(data) // 0x200):
        t = ecb_enc(k2, (sector0 + s).to_bytes(16, 'big'))
        for b in range(0, 0x200, 16):
            blk = data[s * 0x200 + b: s * 0x200 + b + 16]
            x = bytes(a ^ c for a, c in zip(blk, t))
            y = ecb_enc(k1, x)
            out += bytes(a ^ c for a, c in zip(y, t))
            t = gf_mul(t)
    return bytes(out)


def pfs0(files):
    names = b''
    entries = b''
    data = b''
    for name, body in files:
        entries += struct.pack('<QQII', len(data), len(body), len(names), 0)
        names += name.encode() + b'\0'
        data += body
    while (0x10 + len(entries) + len(names)) % 0x20:
        names += b'\0'
    return b'PFS0' + struct.pack('<III', len(files), len(names), 0) + entries + names + data


def make_nca(main, rights, key, kaek=None, sect_key_ka=None, header_key=HEADER_KEY, tid=UPD):
    files = [('main', main), ('rtld', b'\x11' * 0x123), ('main.npdm', b'META' + b'\0' * 60)]
    pfs = pfs0(files)
    block = 0x1000
    hashes = b''.join(hashlib.sha256(pfs[i:i + block]).digest() for i in range(0, len(pfs), block))
    ht_size = len(hashes)
    pfs_off = (ht_size + 0x1FF) & ~0x1FF
    body = hashes + b'\0' * (pfs_off - ht_size) + pfs
    body += b'\0' * ((-len(body)) % 0x200)
    sstart = 0xC00
    upper = struct.pack('<II', 7, 0x1234)   # generation, secure value
    hi = upper[::-1]
    enc = ctr(key, hi + (sstart >> 4).to_bytes(8, 'big'), body)

    fh = bytearray(0x200)
    struct.pack_into('<HBBBB', fh, 0, 2, 1, 2, 3, 0)
    fh[0x08:0x28] = hashlib.sha256(hashes).digest()
    struct.pack_into('<II', fh, 0x28, block, 2)
    struct.pack_into('<QQQQ', fh, 0x30, 0, ht_size, pfs_off, len(pfs))
    fh[0x140:0x148] = upper

    h = bytearray(0xC00)
    h[0x000:0x100] = os.urandom(0x100)
    h[0x100:0x200] = os.urandom(0x100)
    h[0x200:0x204] = b'NCA3'
    h[0x204] = 0
    h[0x205] = 0            # program
    h[0x206] = 2
    h[0x207] = 0            # key area: application
    struct.pack_into('<QQ', h, 0x208, sstart + len(enc), tid)
    h[0x220] = GEN
    h[0x230:0x240] = rights
    struct.pack_into('<II', h, 0x240, sstart // 0x200, (sstart + len(enc)) // 0x200)
    h[0x280:0x2A0] = hashlib.sha256(bytes(fh)).digest()
    if kaek:
        ka = os.urandom(0x20) + sect_key_ka + os.urandom(0x10)
        h[0x300:0x340] = ecb_enc(kaek, ka)
    h[0x400:0x600] = fh
    return xts_enc_nintendo(header_key, bytes(h)) + enc


def ticket(rights, enc_tk, ttype=0):
    t = bytearray(0x400)
    struct.pack_into('<I', t, 0, 0x10004)
    t[4:0x104] = os.urandom(0x100)
    c = 0x140
    iss = b'Root-CA00000003-XS00000020'
    t[c:c + len(iss)] = iss
    t[c + 0x40:c + 0x50] = enc_tk
    t[c + 0x140] = 2
    t[c + 0x141] = ttype
    t[c + 0x145] = GEN
    struct.pack_into('<QQ', t, c + 0x150, 0x0123456789ABCDEF, 0)
    t[c + 0x160:c + 0x170] = rights
    return bytes(t)


def rights_for(tid):
    return tid.to_bytes(8, 'big') + b'\0' * 7 + bytes([GEN])


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def keys_text(header_key=HEADER_KEY, titlekek=True):
    lines = [
        'aes_kek_generation_source = ' + '00' * 16,
        'header_key = ' + header_key.hex(),
        'key_area_key_application_%02x = %s' % (REV, KAEK.hex()),
        'key_area_key_application_%02x = %s' % (REV - 1, '11' * 16),
        'titlekek_%02x = %s' % (REV - 1, '22' * 16),
    ]
    if titlekek:
        lines.append('titlekek_%02x = %s' % (REV, TITLEKEK.hex()))
    return ('\r\n'.join(lines) + '\r\n').encode()


def make(root, mode, main):
    for d in ('contents', 'es', 'switch/prod.keys'):
        p = os.path.join(root, d)
        if os.path.isdir(p):
            shutil.rmtree(p)
        elif os.path.exists(p):
            os.remove(p)
    write(os.path.join(root, 'expected_main.bin'), main)
    if mode != 'nokeys':
        write(os.path.join(root, 'switch', 'prod.keys'),
              keys_text(os.urandom(32) if mode == 'wrongkeys' else HEADER_KEY, titlekek=mode != 'oldkeys'))
    rights = rights_for(UPD)
    if mode == 'keyarea':
        write(os.path.join(root, 'contents', '%016X.nca' % UPD), make_nca(main, b'\0' * 16, SECT_KEY_KA, KAEK, SECT_KEY_KA))
        return
    write(os.path.join(root, 'contents', '%016X.nca' % UPD), make_nca(main, rights, TITLEKEY))
    tk = TITLEKEY if mode != 'wrongtk' else bytes(16)
    enc_tk = ecb_enc(TITLEKEK, tk)
    others = [ticket(rights_for(0x0100000000010800 + i * 0x1000), os.urandom(16)) for i in range(3)]
    mine = ticket(rights, enc_tk, 1 if mode == 'personal' else 0)
    tickets = others[:2] + ([] if mode == 'noticket' else [mine]) + others[2:]
    idx = 2
    mem = bytearray(os.urandom(0x40000))
    if mode in ('v21', 'nomem'):
        key, cn = os.urandom(16), os.urandom(16)
        tickets[idx] = ctr(key, cn, tickets[idx])
        entry = hashlib.sha256(b'escommon://ticket.bin').digest() + key + cn
        mem[0x1234:0x1234 + 0x40] = entry
    elif mode == 'v9':
        key = os.urandom(16)
        tickets[idx] = ctr(key, ((idx * 0x400) >> 4).to_bytes(16, 'big'), tickets[idx])
        pair = struct.pack('<I', 0) + key + b'\0' * 16 + struct.pack('<I', 1) + os.urandom(16) + b'\0' * 16
        mem[0x2000:0x2000 + len(pair)] = pair
    lst = b''
    for t in tickets:
        if t[0x140:0x145] == b'Root-':
            r = t[0x140 + 0x160:0x140 + 0x170]
        else:
            r = rights        # the list itself is plain
        lst += r + struct.pack('<QI', 1, 0) + b'\0' * 4
    lst += b'\xff' * 0x20
    write(os.path.join(root, 'es', 'common', 'ticket_list.bin'), lst)
    write(os.path.join(root, 'es', 'common', 'ticket.bin'), b''.join(tickets))
    if mode != 'nomem':
        write(os.path.join(root, 'es', 'memory.bin'), bytes(mem))


# ---------------- FAT images for the FAT reader test ----------------

def lfn_entries(name, short11):
    s = 0
    for c in short11:
        s = (((s & 1) << 7) + (s >> 1) + c) & 0xFF
    chars = [ord(c) for c in name] + [0]
    while len(chars) % 13:
        chars.append(0xFFFF)
    parts = [chars[i:i + 13] for i in range(0, len(chars), 13)]
    out = []
    for i, p in enumerate(parts):
        seq = i + 1 | (0x40 if i == len(parts) - 1 else 0)
        e = bytearray(32)
        e[0] = seq
        e[11] = 0x0F
        e[13] = s
        offs = [1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30]
        for o, ch in zip(offs, p):
            struct.pack_into('<H', e, o, ch)
        out.append(bytes(e))
    return b''.join(reversed(out))


def dirent(short11, attr, cluster, size, fat32):
    e = bytearray(32)
    e[0:11] = short11
    e[11] = attr
    if fat32:
        struct.pack_into('<H', e, 20, cluster >> 16)
    struct.pack_into('<HI', e, 26, cluster & 0xFFFF, size)
    return bytes(e)


def make_fat(path, fat32=True):
    bps, spc = 512, 8
    clus = bps * spc
    nclusters = 70000 if fat32 else 20000
    fat_entry = 4 if fat32 else 2
    fatsz = ((nclusters + 2) * fat_entry + bps - 1) // bps
    rsvd = 32 if fat32 else 4
    rootents = 0 if fat32 else 512
    rootsec = rootents * 32 // bps
    tot = rsvd + 2 * fatsz + rootsec + nclusters * spc
    img = bytearray((rsvd + 2 * fatsz + rootsec) * bps)
    bs = bytearray(512)
    bs[0:3] = b'\xEB\x58\x90'
    struct.pack_into('<HBHBHH', bs, 11, bps, spc, rsvd, 2, rootents, 0)
    struct.pack_into('<H', bs, 22, 0 if fat32 else fatsz)
    struct.pack_into('<I', bs, 32, tot)
    if fat32:
        struct.pack_into('<II', bs, 36, fatsz, 0)
        struct.pack_into('<I', bs, 44, 2)
    bs[510:512] = b'\x55\xAA'
    img[0:512] = bs
    fat = [0] * (nclusters + 2)
    fat[0] = 0x0FFFFFF8 if fat32 else 0xFFF8
    fat[1] = 0x0FFFFFFF if fat32 else 0xFFFF
    eoc = 0x0FFFFFFF if fat32 else 0xFFFF
    data = {}
    nxt = [3 if fat32 else 2]

    def alloc(nbytes, scatter=False):
        n = max(1, (nbytes + clus - 1) // clus)
        cl = []
        for i in range(n):
            c = nxt[0]
            nxt[0] += 2 if scatter else 1   # a gap between clusters, to test the chain
            cl.append(c)
        for a, b in zip(cl, cl[1:]):
            fat[a] = b
        fat[cl[-1]] = eoc
        return cl

    def put(cl, body):
        for i, c in enumerate(cl):
            data[c] = body[i * clus:(i + 1) * clus].ljust(clus, b'\0')

    content = bytes((i * 7 + 3) & 0xFF for i in range(clus * 5 + 123))
    fcl = alloc(len(content), scatter=True)
    put(fcl, content)
    other = b'not this one'
    ocl = alloc(len(other))
    put(ocl, other)
    savedir = lfn_entries('80000000000000e1', b'80000~1    ') + dirent(b'80000~1    ', 0x20, fcl[0], len(content), fat32)
    savedir += lfn_entries('8000000000000120', b'80000~2    ') + dirent(b'80000~2    ', 0x20, ocl[0], len(other), fat32)
    savedir = b'\xE5' + b'\0' * 31 + savedir      # a deleted entry first
    scl = alloc(len(savedir))
    put(scl, savedir)
    root_entries = dirent(b'SYSTEM     ', 0x08, 0, 0, fat32) + lfn_entries('save', b'SAVE       ') + dirent(b'SAVE       ', 0x10, scl[0], 0, fat32)
    if fat32:
        fat[2] = eoc
        data[2] = root_entries.ljust(clus, b'\0')
    for i in range(2):
        off = (rsvd + i * fatsz) * bps
        for c, v in enumerate(fat):
            if fat32:
                struct.pack_into('<I', img, off + c * 4, v)
            else:
                struct.pack_into('<H', img, off + c * 2, v)
    if not fat32:
        r = (rsvd + 2 * fatsz) * bps
        img[r:r + len(root_entries)] = root_entries
    last = max(data)
    img += bytes((last - 1) * clus)
    base = (rsvd + 2 * fatsz + rootsec) * bps
    for c, body in data.items():
        img[base + (c - 2) * clus: base + (c - 1) * clus] = body
    with open(path, 'wb') as f:
        f.write(img)
    with open(path + '.expected', 'wb') as f:
        f.write(content)


if __name__ == '__main__':
    if sys.argv[1] in ('fat', 'fat16'):
        make_fat(sys.argv[2], fat32=sys.argv[1] == 'fat')
    elif sys.argv[1] == 'selftest':   # the Switch XTS here matches the cryptography library's XTS with a big-endian tweak
        k, d = os.urandom(32), os.urandom(0x400)
        mine = xts_enc_nintendo(k, d, 5)
        ref = b''
        for s in range(2):
            e = Cipher(algorithms.AES(k), modes.XTS((5 + s).to_bytes(16, 'big'))).encryptor()
            ref += e.update(d[s * 0x200:(s + 1) * 0x200]) + e.finalize()
        assert mine == ref
        print('gameread fixture selftest ok')
    else:
        root, mode = sys.argv[1], sys.argv[2]
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import splat3_ref
        make(root, mode, splat3_ref.make_nso(splat3_ref.TEST_TABLE))
