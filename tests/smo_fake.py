# Builds a made-up Super Mario Odyssey FileN.bin with the documented layout, for tests only.
import struct, zlib
import byml
from byml import Int, UInt, Float, Int64, UInt64, Double

SIZE = 0x20000C  # same padded size EdiZon writes

def doc(coins, full_stickers=False):
    shines = [{"Name": f"Shine_{i:03}", "IsGot": i % 3 == 0, "IsHintTalked": False} for i in range(40)]
    return {
        "CoinNum": Int(coins),
        "TotalCoinNum": Int(coins * 10),
        "PlayerJumpCount": UInt(12345),
        "ItemCloth": ["Mario", "MarioAloha", "MarioExplorer"] + [""] * 47,
        "ItemCap": ["Mario", "MarioAloha", "MarioFuture"] + [""] * 47,
        "ItemSticker": (["StickerCap", "StickerCity", "StickerClash", "StickerForest", "StickerLake"] if full_stickers
                        else ["StickerCap"] + [""] * 19),
        "ItemGift": [""] * 30,
        "CurrentClothName": "MarioAloha",
        "CurrentCapName": "Mario",
        "ShineData": shines,
        "HackDictionary": {"Frog": True, "Goomba": True, "Tank": False},
        "AchievementSaveData": [{"GetTime": Int(1510358823), "IsGet": True, "Name": "Scenario_Ending"}],
        "PlayTime": Double(3600.5),
        "LastSaveTime": Int64(1700000000123),
        "Seed": UInt64(18446744073709551615),
        "CameraSpeed": Float(1.5),
    }

def make(coins, full_stickers=False):
    body = byml.Writer(doc(coins, full_stickers), be=False, version=3).get_bytes()
    data = bytearray(SIZE)
    struct.pack_into("<III", data, 4, 1, SIZE, len(body))
    data[0x10:0x10 + len(body)] = body
    struct.pack_into("<I", data, 0, zlib.crc32(bytes(data[4:])) & 0xffffffff)
    return bytes(data)
