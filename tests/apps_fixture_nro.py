"""The smallest .nro with a version in its NACP, for the PC build's tests."""
import struct

def nro(version, fill):
    size = 0x1000
    b = bytearray(size)
    b[0x10:0x14] = b"NRO0"
    struct.pack_into("<I", b, 0x18, size)
    aset = bytearray(0x100 + 0x4000)
    aset[0:4] = b"ASET"
    struct.pack_into("<QQ", aset, 0x18, 0x100, 0x4000)
    aset[0x100 + 0x3060:0x100 + 0x3060 + len(version)] = version.encode()
    b[0x40:0x40 + len(fill)] = fill
    return bytes(b + aset)
